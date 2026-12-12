# Roadmap

EnoaOS is built entirely on its own kernel. The goal is a developer
operating system for web, game and mobile development with EnoaSoft
licensing and tooling. Milestones are ordered by dependency.

## Done

| Version | Highlights |
|---|---|
| 0.1 | UEFI bootloader, framebuffer console, GDT/IDT, physical memory, PS/2 keyboard, shell |
| 0.2 | Virtual memory, heap, ACPI, APIC, preemptive scheduler, ring-3 processes, syscalls |
| 0.3 | FPU/SSE state, PCI, AHCI, GPT, FAT32 (read), VFS, programs loaded from disk |
| 0.4 | FAT32 write, real-time clock, SHA-256, user accounts, first-boot setup, login |
| 0.5 | Ed25519 license keys, editions, watermark, wallpapers, app bundles, key tool |
| 0.6 | Installer/live ISO (VirtualBox), GPT + FAT32 formatting, in-place upgrade, signed updates with rollback |

## Next

The product target is a working developer OS, including Enoa Engine and an
editor such as VS Code. See [DEVELOPER_PLATFORM.md](DEVELOPER_PLATFORM.md) for
dependencies and acceptance criteria; these applications are not yet supported.

### 0.7 Networking (done: drivers, TLS, activation, online updates)
- Done: Intel e1000 and AMD PCnet drivers, lwIP (DHCP, DNS, TCP), HTTPS with
  TLS 1.2 (BearSSL) and certificate validation, online license activation
  with seat counting and the reference activation server; 0.7.1 online update
  channel (`channel.json` over HTTPS, verified download, install at next start).
  0.7.2 network system calls for programs (TCP/TLS sockets, DNS, ICMP) with
  the `ping` and `fetch` programs.
- Next: virtio-net, TLS 1.3, listening sockets and UDP for programs.

### 0.8 Desktop, first steps
- Initial keyboard-operated desktop and one retained terminal window are implemented;
  see [DESKTOP.md](DESKTOP.md) for controls and current limits.
- Start and Settings now offer working keyboard navigation, terminal launch,
  logout/shutdown, persisted keyboard layout and edition-aware wallpaper selection.
- PS/2 and USB-tablet mouse, double-buffered compositor on the framebuffer.
- Windows with title bars, focus and dragging; desktop with wallpaper and the
  license watermark; a panel with clock and edition.
- **EnoaOS Terminal**: a windowed terminal for the shell, with scrollback,
  colours and copy/paste; the console shell remains as a fallback.

- Done (0.8.0) as developer tools: ANSI/VT100 terminal and keys, the `edit`
  editor with syntax highlighting, a user heap with `malloc`, a C library
  (`user/libc`) and Lua 5.4 with a REPL.

### 0.9 Online services and POSIX-like userspace
- Started in 0.8.0: C library with stdio, stdlib, string, math, setjmp, time.
- Done: TinyCC on EnoaOS (`tcc`, static programs, Ctrl+R in Enoa Studio),
  POSIX layer in libc (`open`/`read`/`lseek`, `getcwd`/`chdir`, `stat`).
- `fork`/`exec`/`wait`, pipes, signals, environment variables, a PTY layer;
  a C compiler (TinyCC first, then clang) running on EnoaOS.

### 0.10 Hardware and installer
- Done early (0.7.3): xHCI with USB keyboards and mice, NVMe, Intel I21x and
  Realtek Ethernet, AHCI spin-up, native resolution, firmware boot entry.
- Done (0.7.4): USB hubs, USB flash drives and disks mounted under /media.
- Done (0.7.5): all CPU cores (big kernel lock), exFAT.
- Done (0.7.6-0.7.7): scheduler, allocators and file I/O outside the big kernel lock.
- Network, console and keyboard outside the big lock, I²C touchpads, Wi-Fi, SMAP/SMEP.
- Graphical installer; own journaling file system (EnoaFS) with permissions.

### Boot chain and recovery (security track, before 1.0)

Each milestone is done only when its check passes in QEMU; VirtualBox and
real PCs follow as listed.

| Milestone | Result | Done when |
|---|---|---|
| **Safe ELF loading** — done (`boot/elf_check.h`, `make test-boot-elf`) | Before allocating or copying, EnoaBoot validates the ELF header (class, machine, type, header sizes), that the program header table lies inside the file, each `PT_LOAD` segment's `p_offset + p_filesz` inside the file, `p_filesz <= p_memsz`, no arithmetic overflow in offsets, addresses and sizes, segments inside the higher half and not overlapping, and that `e_entry` lies in an executable segment. Today it checks only the magic, class and machine and copies segments as described. | A valid kernel boots. Truncated files, a program header table or segment pointing past the end of the file, `p_filesz > p_memsz`, overflowing sizes and an entry point outside executable code each stop with a readable message on screen and serial before control is handed over (one QEMU case per image, built by a test script). |
| **Memory map and start-up diagnostics** — done in QEMU (`make test-boot-diag`); VirtualBox and real PCs remain | Before `ExitBootServices()` the loader sizes its own output buffer for the whole map (today 8 pages; entries beyond them are dropped silently) and retries `GetMemoryMap` with a larger buffer when it grows. Every loader phase is numbered on screen and serial; the kernel's first serial line confirms it received the boot info (map count, framebuffer, ACPI). | QEMU: normal start, and a start with a map larger than the original capacity (fragmented memory via `-m` and reserved ranges, or a test hook) gives the full map to the kernel — no silent truncation. A hang can be attributed to "last loader phase N" or "kernel acknowledged". |
| **Verified boot** — done in QEMU with own keys (docs/SECURE_BOOT.md, `make test-secure-boot`); VirtualBox and real PCs remain | A documented and then implemented chain of trust: UEFI Secure Boot verifies the signed EnoaBoot (shim or EnoaSoft's own db key), EnoaBoot verifies an Ed25519 signature over `kernel.elf` and `initrd.img` with a key compiled into the signed loader, and the kernel keeps verifying updates (separate update key). Includes key management: where the db/loader/kernel keys live, rotation, revocation (dbx, key versions in the boot config), and what developers use (their own MOK or Secure Boot off). | With Secure Boot enabled in OVMF (enrolled test keys), the original release boots; a modified kernel or initrd is refused with a message; a loader signed with an unknown key is refused by the firmware. Then on VirtualBox (EFI with Secure Boot) and at least one real PC. |
| **Update that survives power loss** — done in QEMU (`make test-ab-update`, docs/UPDATES.md); VirtualBox and real PCs remain | A/B system slots: the update is written to the inactive slot, verified (signature and hashes of the written files), and only then selected for the next start in a small boot state file written atomically. The previous working version stays until the new one confirms a successful start (after login or a health check); EnoaBoot falls back after N failed starts. The boot menu offers the previous version and diagnostics. | On a disk copy in QEMU the update is interrupted at each phase (download, writing the slot, verification, switching, first start, confirmation). After every restart either the complete old or the complete new version starts, without repairing the disk by hand; a scripted test cuts power (kills QEMU) at each phase. Then VirtualBox and a real PC. |

### 1.0 Developer platform
- Ports: LLVM/clang, git, Python; web runtimes (Lua and `edit` exist since 0.8.0).
- Enoa Engine and EnoaCore as native applications; package manager.

## Long term
- Android SDK and emulator support for mobile development.
- Vulkan-capable GPU drivers for game development.
- Secure Boot with an EnoaSoft-signed bootloader.

## Central platform services (planned)

[EnoaOS Control Center integration contract](CONTROL_CENTER.md): separate private backend/admin repository, online accounts with offline profile access, short 4-4-4-4 redemption codes retaining signed license verification, device registration and explicit opt-in sanitized diagnostics. The existing v1 activation service and local accounts remain unchanged. Current definition-database security work is paused at the experimental staging milestone; no production enablement.
