# EnoaOS architecture

This document describes how EnoaOS 0.6 is put together, from power-on to a
running user program. File references point into the repository.

## Boot flow

```text
UEFI firmware
  └─ \EFI\BOOT\BOOTX64.EFI   (EnoaBoot, boot/main.cpp)
       1. pick a GOP video mode (largest RGB/BGR mode ≤ 1280×800)
       2. find the ACPI RSDP in the configuration table
       3. load \EnoaOS\kernel.elf (ELF64) into EnoaOS-owned pages
       4. build page tables: identity map, HHDM, kernel at -2 GiB
       5. ExitBootServices, convert the memory map
       6. load CR3, switch stack, jump to kernel_start(BootInfo*)
  └─ kernel_start (kernel/arch/x86_64/entry.asm) → kmain (kernel/main.cpp)
```

### Boot protocol

`common/bootinfo.h` defines the only contract between EnoaBoot and the
kernel. It uses fixed-width fields because the bootloader is compiled for
the Microsoft x64 ABI (PE32+) and the kernel for System V.

| Field | Meaning |
|---|---|
| `magic` | `"ENOABOOT"`, checked before anything else |
| `fb` | physical + HHDM address, resolution, pitch, pixel format |
| `mem_regions` / `mem_count` | merged memory map: usable, reserved, ACPI, kernel |
| `rsdp_phys` | ACPI root pointer |
| `kernel_phys/virt/size` | where the kernel image lives |
| `pml4_phys` | the bootloader's page tables (the kernel replaces them) |
| `initrd_phys/size` | RAM disk loaded from `\EnoaOS\initrd.img` (live/installer boot), 0 otherwise |

Memory allocated by EnoaBoot for the kernel image, stack, page tables and the
boot info uses the OS-loader memory type `0x80000000` and is reported as
`MEM_KERNEL`, so the kernel never hands it out.

## Kernel initialisation order (`kmain`)

1. serial port, framebuffer console
2. GDT + TSS, IDT
3. physical memory manager (bitmap over the memory map)
4. virtual memory: new PML4 with only the upper half, W^X for kernel sections
5. heap, then C++ global constructors
6. ACPI tables → Local APIC → IOAPIC (PIC masked)
7. FPU/SSE, scheduler, LAPIC timer (calibrated against PIT channel 2)
8. keyboard (IOAPIC), `syscall`/`sysret` MSRs, interrupts on
9. PCI → AHCI → partitions → mount FAT32 as `/`
10. `statusd` kernel thread, shell (first-boot setup, login)

## Virtual address space

```text
0x0000000000400000  user program image (static ELF)
  ... image end      user heap (BRK, zeroed pages, grows up, ≤ 1 GiB)
0x00007FFFFFEFF000  user stack (1 MiB, grows down), argument string at the top
─────────────────── canonical hole ───────────────────
0xFFFF800000000000  HHDM: all RAM, 2 MiB pages            (shared by every process)
0xFFFF900000000000  kernel heap (grows on demand, ≤ 1 GiB)
0xFFFFFFFF00000000  MMIO window, 4 KiB uncached pages (LAPIC, IOAPIC, AHCI)
0xFFFFFFFF80000000  kernel image: .text R-X, .rodata R--, .data/.bss RW-
```

The upper half (PML4 entries 256–511) is created once at boot and copied
into every process, so kernel mappings are identical everywhere. The lower
half belongs to the process and is freed when the process is reaped.

## Memory management (`kernel/mm/`)

- **PMM** (`pmm.cpp`): one bit per 4 KiB frame. The low 1 MiB is reserved.
  `alloc_pages(n)` returns zeroed, physically contiguous frames.
- **VMM** (`vmm.cpp`): 4-level page walks through the HHDM, `map`/`unmap`,
  `translate`, `is_user_range` for syscall pointer checks, `map_mmio`.
- **Heap** (`heap.cpp`): first-fit free list with 32-byte headers, block
  splitting, coalescing and magic values that catch double frees and
  corruption. Backs `operator new` and `delete`.

## Interrupts and time (`kernel/arch/x86_64/`)

| Vector | Source |
|---|---|
| 0–31 | CPU exceptions; double fault runs on IST1 |
| 32 | Local APIC timer, 100 Hz |
| 33 | keyboard (ISA IRQ 1 through the IOAPIC, ACPI overrides applied) |
| 0xFF | APIC spurious |

`isr_dispatch` handles every vector: exceptions from ring 0 show the panic
screen, exceptions from ring 3 kill only the faulting process, everything
else gets a LAPIC EOI and then a possible reschedule (`preempt_point`).

## Scheduling (`kernel/sched/`)

- A `Thread` owns a 64 KiB kernel stack and a 512-byte FXSAVE area.
- `switch_context` (switch.asm) saves callee-saved registers and swaps
  stacks; the scheduler swaps FPU state, CR3, TSS.RSP0 and the syscall
  stack around it.
- Round-robin run queue with 50 ms slices; sleeping threads are woken from
  the timer tick; `WaitQueue` blocks threads until an event; `Mutex` is
  built on top. Each CPU has an idle thread that halts it; the bootstrap
  CPU's idle thread also reaps dead threads.

## Multiple CPUs (`arch/x86_64/smp.cpp`, `lib/bkl.cpp`)

- `smp::start` wakes every CPU from the ACPI MADT with INIT-SIPI-SIPI. The
  trampoline (`ap_trampoline.asm`, copied to 0x8000) goes from real mode to
  long mode on temporary page tables and enters `ap_entry`, which loads the
  kernel page tables, its own GDT/TSS, the shared IDT, FPU, syscall MSRs and
  LAPIC timer. `smp=off` in `\EnoaOS\boot.cfg` keeps one CPU.
- Per-CPU data (`percpu.h`) is reached through GS; `swapgs` on every ring
  change keeps the user value in `KERNEL_GS_BASE`. It holds the current and
  idle thread, the time slice and the GDT/TSS.
- **Locks.**
  - `SpinLock` (`lib/spinlock.h`), always with interrupts off, protects
    short sections shared between CPUs: the scheduler (`rq_lock`: run queue,
    thread list, states, wait queues), the page allocator, the heap, the
    CMOS clock and the VFS mount table.
  - `Mutex` (`lib/mutex.h`) is a sleeping lock guarded by a spinlock;
    `WaitQueue::wait_unlocking` takes the scheduler lock before the spinlock
    is dropped, so no unlock is missed. File systems (one per volume) and
    disk drivers (one per port or controller) use it.
  - The VFS pins the mount an operation works on; unmounting waits until no
    operation is in flight, and open files on a removed drive return an error
    instead of touching a deleted file system.
  - The **big kernel lock** (`lib/bkl.h`) belongs to a thread
    (`Thread::holds_bkl`). Kernel threads, device interrupts and most system
    calls run under it, so drivers, file systems and the network stack still
    run on one CPU at a time and their `IrqGuard` sections keep the
    single-CPU meaning. The timer tick, idle loops, the allocators, the
    cheap system calls (sleep, yield, getpid, uptime) and the file system
    calls (open, read, write, close on files, stat, readdir, mkdir, unlink)
    do not take it. USB disk I/O takes it, because draining the xHCI event
    ring may deliver keyboard input.
  - `schedule()` drops the big lock of the thread it switches out; a thread
    that holds it is only picked when the lock can be taken at once, so a CPU
    runs other work instead of spinning. `rq_lock` stays held across
    `switch_context` and is released by the thread switched in.
  - Lock order: big lock, then spinlocks; never the other way round.
- One shared run queue; only the bootstrap CPU keeps global time and wakes
  sleepers. After the first second `uptime_ms` comes from the TSC, so
  busy-wait timeouts on any CPU never depend on another CPU's interrupts.
  The current thread is read from GS in one instruction, so a thread moved to
  another CPU never sees the old CPU's data.
- A CPU that makes a thread ready sends a RESCHEDULE IPI (vector 0xF0) to
  one idle CPU, which otherwise would notice the work only at its next tick.
- Next steps: a lock for the network stack (lwIP, sockets), the console and
  the keyboard, so the remaining system calls can leave the big lock.

## Processes and system calls (`kernel/proc/`)

- `process::spawn` loads an ELF from the VFS into a new address space, maps
  a stack, copies the argument string and creates a ring-3 thread that enters
  user mode through `iretq`.
- System calls use `syscall`; the entry stub switches to the thread's kernel
  stack, saves registers into a `SyscallFrame` and calls `syscall_dispatch`.
  Every user pointer is validated against the page tables first.
- File descriptors 0–2 are reserved for the console; `OPEN` returns 3+.
- See [SYSCALLS.md](SYSCALLS.md) for the full ABI.

## Storage (`kernel/drivers/`, `kernel/fs/`)

```text
AHCI port (DMA through a 128 KiB bounce buffer, polled completion)
  └─ BlockDevice "sata0"
       └─ GPT / MBR scan → BlockDevice "sata0p1" (offset view)
            └─ FAT32 (fat32.cpp) → vfs::FileSystem → mounted at "/"
```

FAT32 writes go straight to disk (write-through), updating every FAT copy
and the FSInfo free-cluster hint. New names that do not fit 8.3 get long
file name entries with a `NAME~N` short alias.

## Accounts (`kernel/sys/users.cpp`)

`/etc/passwd` lines are `name:salt:hash:role:home`. The hash is SHA-256
over salt + password, stretched 10 000 times, compared in constant time.
The first boot runs a setup wizard; afterwards the shell requires a login.

## Userspace (`user/`)

Programs are static ELF64 executables linked at 4 MiB against `libenoa`
(syscall wrappers, `printf`, `read_line`, `malloc`/`new`). `crt0` stores the
argument pointer, calls `main` and exits with its return value. The build
installs every program to `/bin` on the disk image.

- `malloc.cpp`: boundary-tag allocator with segregated free lists (16-byte
  size classes up to 1 KiB, then powers of two), immediate coalescing,
  in-place `realloc`; it grows the heap with `BRK` in 256 KiB steps.
- `format.cpp`: the C99 `printf` engine shared by `enoa::printf`, `snprintf`
  and libc's streams; floating point goes through x87 `long double`.
- `libc/`: a C library for ported code. `main(void)` in `libc.c` splits the
  argument string into `argv` and calls the program's `main`, renamed to
  `__enoa_c_main` at compile time. `stdin` is a line editor with history
  (VT100 keys), `stdout` is line buffered. `check.cpp` asserts at compile
  time that libc's copy of the syscall numbers matches `common/syscalls.h`.
- The console is a VT100-style terminal: `console.cpp` parses CSI/SGR
  sequences into per-cell foreground and background colours, the keyboard
  driver turns navigation keys into escape sequences, and the kernel's own
  `getchar` decodes them back for the built-in shell.

## Licensing (`kernel/sys/license.cpp`, `kernel/sys/appearance.cpp`)

After the root file system is mounted, `license::init` reads `/etc/license`,
decodes the Base32 key, verifies its Ed25519 signature against the public key
compiled into the kernel and checks the expiry against the RTC. The resulting
edition drives `appearance` (watermark overlay in the console, wallpaper lock),
`bundles` (which app bundles may be installed into `/apps`) and is exposed to
programs through the `LICENSE_INFO` syscall. See [LICENSING.md](LICENSING.md).

The console keeps a grid of characters and colours so it can repaint the
screen for gradient wallpapers and re-blend the watermark after scrolling.

## Live boot, installer and updater (`kernel/sys/installer.cpp`, `updater.cpp`)

The ISO carries an El Torito EFI image with EnoaBoot, the kernel and
`initrd.img`, a FAT32 image of the whole system. When the boot info has an
initrd, the kernel registers it as block device `ram0`, mounts it as `/` and
runs in live mode. `install` writes a GPT (protective MBR, primary and backup
header, CRC32), formats the partition with the kernel's FAT32 formatter,
mounts it at `/mnt` (VFS mount table) and copies the system tree. An upgrade
copies only system paths and keeps `/etc`, `/home` and `/apps`.

`update` verifies `.enu` packages (Ed25519 over a SHA-512 digest), backs up
every file it will replace into `/system/backup/<version>/` with a manifest,
writes the new files and `/etc/os-release`. `update rollback` replays the
manifest. See [UPDATES.md](UPDATES.md).

## Protected system data

`kernel/sys/fs_policy` is the single gate for changing files: `vfs::open`
with write, create, truncate or append, `vfs::mkdir` and `vfs::unlink` all
call `fs_policy::check()` before touching a file system, so it applies to
system calls, the shell's file commands, the file manager and kernel code
alike. Paths are normalized and compared without regard to letter case, as
FAT32 and exFAT look names up (long names only; FAT short aliases such as
`ENOAOS~1` are not resolved by the driver).

| Zone | Scope needed |
|---|---|
| `/EFI`, `/EnoaOS` | `BOOT` |
| `/bin`, `/lib`, `/apps`, `/system`, `/etc` (rest) | `SYSTEM` |
| `/system/update`, `/system/backup` | `UPDATE` |
| `/etc/passwd`, the `/home` folder itself | `ACCOUNTS` |
| `/etc/keymap`, `wallpaper`, `hostname`, `setup.lang`, `update-policy`, `update-channel`, `hosts` | `SETTINGS` |
| `/etc/license*`, `activation*`, `machine-id` | `LICENSE` |
| `/etc/studio.domains` | `DOMAINS` |
| the `/media` folder, `/mnt` (install target) | `MOUNTS` |

A scope is held by a kernel thread only inside the code that does that
maintenance (`fs_policy::Grant` for the duration of the call): the
installer, the updater and the pre-login update, account and license
management, the settings that store keymap and wallpaper, USB mounting.
User processes never hold one, whichever account started them; there is no
administrator override. Programs change project domains only through the
`PROJECT_DOMAIN` system call, which validates the name, refuses the system's
own service names and localhost, and rewrites the file itself.

Not covered yet: reading is not restricted (`/etc/passwd` holds salted,
stretched hashes), processes do not carry a user identity, so a program can
change another account's home folder, and the shell's commands for
system maintenance (`update`, `install`, `license`, `useradd`) are open to
whoever is logged in at the console.
