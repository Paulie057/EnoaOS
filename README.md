<div align="center">

# EnoaOS

**A developer operating system built from scratch by EnoaSoft.**
Own UEFI bootloader · own x86-64 kernel in C++20 · own drivers · own userspace

[![CI](https://github.com/Paulie057/EnoaOS/actions/workflows/ci.yml/badge.svg)](https://github.com/Paulie057/EnoaOS/actions/workflows/ci.yml)
[![License: Source-Available](https://img.shields.io/badge/license-source--available-orange)](LICENSE)
![Version](https://img.shields.io/badge/version-0.6%20%22Genesis%22-blue)
![Arch](https://img.shields.io/badge/arch-x86__64-lightgrey)
![Firmware](https://img.shields.io/badge/boot-UEFI-lightgrey)
![Language](https://img.shields.io/badge/C%2B%2B-20-informational)

[Česky](README.cs.md) · [VirtualBox](docs/VIRTUALBOX.md) · [Real PCs](docs/HARDWARE.md) · [Updates](docs/UPDATES.md) · [Architecture](docs/ARCHITECTURE.md) · [Building](docs/BUILDING.md) · [Syscalls](docs/SYSCALLS.md) · [Roadmap](docs/ROADMAP.md) · [Changelog](CHANGELOG.md)

<img src="docs/images/personal-edition-0.5.png" alt="EnoaOS 0.5: first-boot setup, license activation and the aurora wallpaper of the Personal edition" width="860">

</div>

---

> [!IMPORTANT]
> EnoaOS is **source-available, not open source**. You may read and study the
> code and build it for private evaluation. Redistribution, commercial use and
> derivative works require permission from EnoaSoft. See [LICENSE](LICENSE).

> [!WARNING]
> EnoaOS is pre-alpha software that runs with full hardware privileges and
> **writes to disks**. Use QEMU, or a spare machine with no data you care about.

## Table of contents

- [Vision](#vision)
- [Features](#features)
- [Quick start](#quick-start)
- [Using the system](#using-the-system)
- [Project layout](#project-layout)
- [Editions and licensing](#editions-and-licensing)
- [Roadmap](#roadmap)
- [Contributing](#contributing)
- [Security](#security)
- [License](#license)

## Vision

EnoaOS is meant to become EnoaSoft's operating system for developers of web
applications, games and mobile apps: a fast, focused system with its own
kernel, user accounts set up during installation, a licensing model with
Free, Personal (Osobni) and EnoaSoft editions, and first-class integration
of EnoaSoft tools such as **Enoa Engine**.

Today it is an early but real operating system: it boots on UEFI machines,
manages memory and processes, reads and writes a FAT32 disk, runs isolated
user programs and has local user accounts.

## Features

| Area | What works today |
|---|---|
| **Boot** | `EnoaBoot`, a UEFI application written without gnu-efi: GOP video mode, ELF64 kernel loader, 4-level page tables (HHDM + higher-half kernel), memory map hand-off · **verified boot** (Secure Boot with EnoaSoft's own keys, signed kernel and RAM disk) · validated kernel ELF · numbered start-up phases |
| **Memory** | Bitmap physical allocator · own page tables with no identity map · W^X kernel sections + NX · kernel heap (`kmalloc`, `new`/`delete`) · per-process address spaces |
| **CPU & interrupts** | **All CPU cores** (INIT-SIPI start-up, per-CPU GDT/TSS/timer via GS; programs, scheduler, memory allocators and file I/O run in parallel; wake-up IPIs) · GDT/TSS with IST stack for double faults · 256-vector IDT · ACPI (MADT, FADT, S5 power-off) · Local APIC timer · IOAPIC · legacy PIC disabled · FPU/SSE state saved on every switch |
| **Scheduling** | Preemptive round-robin (50 ms slices) · kernel threads · sleep · wait queues · mutexes · dead-thread reaper |
| **Userspace** | Ring 3 processes · `syscall`/`sysret` · ELF loader · arguments + working directory · file descriptors · a crashing process never takes the kernel down · Ctrl+C / `kill` |
| **Real PCs** | USB 3 (xHCI) with hubs, keyboards, mice and flash drives (mounted under `/media`), hot-plug, NVMe SSDs, AHCI port spin-up, Intel I21x / Realtek RTL8111 Ethernet, native resolution, firmware boot entry, reset without PS/2 · [hardware guide](docs/HARDWARE.md) |
| **Storage** | PCI enumeration · AHCI SATA and NVMe drivers · GPT and MBR partitions · FAT32 and **exFAT** read and write with long Unicode names and timestamps · VFS |
| **System** | CMOS real-time clock · SHA-256/SHA-512 · RDRAND entropy · local user accounts (`/etc/passwd`, salted and stretched hashes) · first-boot setup · login |
| **Install & update** | Installer/live ISO for VirtualBox and USB · live system from a RAM disk · GPT + FAT32 formatting · clean install or in-place upgrade keeping user data · signed `.enu` update packages (own update key) installed into **A/B slots** that survive power loss, with automatic fallback and rollback · online update channel over HTTPS |
| **Licensing** | Ed25519-signed license keys verified offline · Free / Osobni / EnoaSoft editions · "Activate EnoaOS" watermark · edition-gated wallpapers and app bundles · key issuing tool |
| **Developer tools** | ANSI/VT100 terminal (256 and true colours, cursor control, VT keys) · `edit`, a full-screen editor with syntax highlighting for C/C++, JS/TS, Python, Lua, Rust, Go, shell, JSON, Makefile and Markdown · **TinyCC**: a C compiler on the system (`tcc`, Ctrl+R in Enoa Studio) · **Lua 5.4** with an interactive REPL · a C library (`stdio`, `stdlib`, `string`, `math`, `setjmp`, `time`) for porting C code · `malloc`/`new` for programs · 1 MiB stacks |
| **Shell** | `ls cd pwd cat mkdir rm touch cp echo >` · `run bg ps kill` · `disks lspci acpi cpu mem` · `whoami users useradd passwd logout` · `license wallpaper bundles` · `date uptime reboot shutdown` |
| **Programs** | `edit`, `tcc`, `lua`, `hello`, `note`, `cat`, `ls`, `mandel`, `bounce`, `primes`, `fputest`, `spawner`, `crash`, plus `enoa` (EnoaSoft bundle), built against `libenoa` |

## Quick start

### VirtualBox (no build tools needed)

1. Download `enoaos-X.Y.Z.iso` from the [releases](https://github.com/Paulie057/EnoaOS/releases)
   or the latest CI run, or build it with `make iso`.
2. New VM: type *Other (64-bit)*, **Enable EFI**, 1 GB RAM, 8 GB disk on the **SATA** controller, ISO in the optical drive.
3. Boot, type `install`, pick disk 1, confirm with `ANO`, remove the ISO, `reboot`.

Step-by-step guide and a VM creation script: [docs/VIRTUALBOX.md](docs/VIRTUALBOX.md).

### Requirements

Ubuntu 24.04 / Debian 12 (other Linux distributions work with equivalent packages):

```sh
sudo apt install clang lld nasm python3-pil fonts-dejavu-core \
                 mtools dosfstools gdisk qemu-system-x86 qemu-utils ovmf \
                 xorriso python3-cryptography exfatprogs sbsigntool
pip install --break-system-packages virt-firmware   # only for make test-secure-boot
```

### Build and run

```sh
git clone https://github.com/Paulie057/EnoaOS.git
cd EnoaOS
make            # builds build/enoaos.img (64 MiB GPT disk image)
make run        # boots it in QEMU with OVMF; the serial log goes to your terminal
make iso        # installer/live ISO: build/enoaos-X.Y.Z.iso
make run-iso    # boot the ISO in QEMU with an empty disk, like VirtualBox
make update     # signed update package: build/enoaos-X.Y.Z.enu
make test       # headless boot smoke test (the same one CI runs)
make test-install               # ISO -> install -> first boot -> update -> rollback
make test-update-online         # channel.json over HTTPS -> download -> verify -> install
make test-sockets               # ping + fetch over HTTP/HTTPS from user programs
make test-usb test-pc           # USB keyboard/mouse without PS/2; USB-stick install onto NVMe
make test-exfat test-smp        # exFAT stick checked by fsck.exfat; four CPU cores
make test-crypto test-license   # crypto vectors and license tool (needs: pip install cryptography)
```

On first boot EnoaOS asks for a user name, password, computer name and an
optional license key (press Enter for the Free edition), then shows the login prompt. Everything is stored on the disk image, so it
persists across reboots (`make clean` gives you a fresh image).

### Real hardware

Write the ISO to a USB flash drive (Rufus in DD mode, or `dd`), either turn
Secure Boot off or enroll EnoaSoft's db certificate
([docs/SECURE_BOOT.md](docs/SECURE_BOOT.md)), and pick the drive's UEFI entry in the boot menu. EnoaOS starts as a
live system and `install` puts it on an NVMe or SATA disk.

All CPU cores, USB keyboards, mice, hubs and flash drives (FAT32 and exFAT),
NVMe and SATA disks and Intel (I217/I218/I219, 82574L) and Realtek
(RTL8111/8168) Ethernet are supported; Wi-Fi and touchpads are not yet. Details, tips and how to report
a machine: [docs/HARDWARE.md](docs/HARDWARE.md).

More options (debugging with GDB, custom OVMF paths, toolchain notes) are in
[docs/BUILDING.md](docs/BUILDING.md).

## Using the system

The initial desktop includes a keyboard-operated **Enoa Terminal** window.
Win/F1 opens Start; F2 opens system settings for keyboard layout and wallpaper.
Use Enter / Ctrl+T to open it and Ctrl+D / Esc at the shell prompt to hide it.
`desktop`, `terminal` and `console` switch views. See [desktop controls and limits](docs/DESKTOP.md).
The [developer platform plan](docs/DEVELOPER_PLATFORM.md) tracks the work required
for native Enoa Engine, development tools and eventually VS Code / Code - OSS.

```text
paulie@devbox /Users/paulie > help                     # all commands
paulie@devbox /Users/paulie > code /Users/paulie/Projects/web     # Enoa Studio: files, editor, live preview, own domain
paulie@devbox /Users/paulie > edit main.c               # full-screen editor: ^S save, ^Q quit, ^F find
paulie@devbox /Users/paulie > tcc -o hello hello.c     # compile C on EnoaOS, then ./hello
paulie@devbox /Users/paulie > lua                      # Lua 5.4 REPL (Ctrl+D quits); lua script.lua runs a file
paulie@devbox /Users/paulie > ls /bin                  # installed programs
paulie@devbox /Users/paulie > run hello                # a ring-3 program that reads the keyboard
paulie@devbox /Users/paulie > bg bounce                # graphics animation in the background
paulie@devbox /Users/paulie > run note todo.txt        # append lines to a file
paulie@devbox /Users/paulie > echo text > file.txt     # write files from the shell
paulie@devbox /Users/paulie > run fputest              # three processes doing SSE math at once
paulie@devbox /Users/paulie > ps                       # threads and processes
paulie@devbox /Users/paulie > disks                    # disks, partitions, file system
paulie@devbox /Users/paulie > ping enoasoft.cz            # programs from /bin also run without `run`
paulie@devbox /Users/paulie > fetch https://enoasoft.cz/ index.html
paulie@devbox /Users/paulie > update online            # download, verify, install at next start
paulie@devbox /Users/paulie > update                   # version, update apply FILE.enu, update rollback
```

Writing your own program takes one C++ file in `user/` and one line in the
`Makefile`; see [docs/SYSCALLS.md](docs/SYSCALLS.md#writing-a-program). C code
builds against `user/libc` ([C programs](docs/SYSCALLS.md#c-programs)); on the
system itself `tcc` compiles C and Lua scripts run directly.

## Project layout

```text
boot/                EnoaBoot - UEFI bootloader (efi.h, main.cpp)
common/              ABI shared by bootloader, kernel and userspace
  bootinfo.h           boot protocol
  syscalls.h           system call numbers and structures
kernel/
  arch/x86_64/         entry, GDT, IDT/ISRs, ACPI, APIC, PIT/PIC, FPU
  mm/                  physical memory, virtual memory, heap
  sched/               scheduler, context switch, timer
  proc/                processes, ELF loader, system calls
  drivers/             console, serial, keyboard, PCI, AHCI, block devices, RTC
  fs/                  VFS, FAT32
  sys/                 user accounts, licensing, wallpapers and bundles
  lib/                 printf, strings, crypto, locks
  shell.cpp            built-in shell
user/                libenoa runtime (malloc, printf) + programs installed to /bin
  libc/                C library for ported C programs (Lua is built with it)
rootfs/              files copied into the root of the disk image (incl. /system/bundles)
keys/dev/            public DEVELOPMENT license signing key pair (tests only)
tests/               host-side unit tests, Lua test scripts
tools/               font generator, license key tool, update package tool
scripts/             smoke/install/license tests, QEMU scenario runner, VirtualBox VM script
docs/                architecture, build guide, syscall reference, roadmap
```

## Editions and licensing

| | Free | Osobni | EnoaSoft |
|---|:---:|:---:|:---:|
| Full operating system | ✓ | ✓ | ✓ |
| "Activate EnoaOS" watermark and upgrade reminder | ✓ | – | – |
| Wallpapers (`wallpaper`) | default only | ✓ | ✓ |
| Commercial use | – | – | ✓ |
| Seats | 1 | 1 | per license (e.g. 10) |
| EnoaSoft bundle offered by the installer (`bundles`) | – | – | ✓ |

<p align="center">
<img src="docs/images/free-edition-0.5.png" alt="Free edition with the Activate EnoaOS watermark" width="420">
<img src="docs/images/enoasoft-edition-0.5.png" alt="EnoaSoft edition installing the EnoaSoft bundle" width="420">
</p>

A license key is a 120-byte document (edition, licensee, seats, expiry, ID)
signed with **Ed25519** and written as Base32 (`ENOA-XXXXXX-…`). The kernel
verifies it **offline** against a public key compiled into it; a changed
character invalidates it. Keys are activated in the first-boot wizard or with
`license activate KEY` / `license activate /path/key.lic`.

```sh
# EnoaSoft, once, on an offline machine:
python3 tools/enoa-license.py keygen --out ~/enoasoft-keys/prod
make LICENSE_PUBKEY=~/enoasoft-keys/prod/public.key        # official builds

# issuing a key for a customer:
python3 tools/enoa-license.py issue --key ~/enoasoft-keys/prod/private.pem \
    --edition personal --licensee "Paulie" --seats 1 --expires 2027-12-31 --out personal.lic
```

Builds made without `LICENSE_PUBKEY` use the public **development** key in
[`keys/dev`](keys/dev/README.md) and say `DEV KEY` in `license`. Seat counting
across machines is enforced by **online activation** (HTTPS, 14-day grace
period, background renewal) against the [activation server](server/activation/README.md). Full design:
[docs/LICENSING.md](docs/LICENSING.md).

## Roadmap

- [x] **0.1** UEFI bootloader, kernel console, GDT/IDT, physical memory, shell
- [x] **0.2** Virtual memory, heap, ACPI/APIC, preemptive multitasking, ring-3 processes
- [x] **0.3** FPU/SSE, PCI, AHCI, GPT, FAT32, VFS, programs loaded from disk
- [x] **0.4** FAT32 write, real-time clock, user accounts, first-boot setup, login
- [x] **0.5** Licensing: Ed25519 keys, editions, watermark, wallpapers, app bundles
- [x] **0.6** Installer/live ISO for VirtualBox, in-place upgrade, signed updates with rollback
- [x] **0.6.5** Intel 82540EM networking, DHCP/DNS and Enoa Web (HTTP text reader)
- [x] **0.7** AMD PCnet (VirtualBox default), HTTPS/TLS 1.2 (BearSSL), online license activation + server
- [x] **0.7.1** Online update channel: HTTPS download, hash + signature check, install at next start
- [x] **0.7.2** Network system calls (TCP/TLS sockets, DNS, ICMP), `ping` and `fetch`
- [x] **0.7.3** Real PCs: USB keyboards/mice (xHCI), NVMe, Intel I219 and Realtek Ethernet, boot from a USB drive
- [x] **0.7.4** USB hubs and USB flash drives (FAT32 under `/media`)
- [x] **0.7.5** All CPU cores (SMP with a big kernel lock), exFAT read/write
- [x] **0.7.6** Scheduler, timer and memory allocators leave the big kernel lock
- [x] **0.7.7** File I/O outside the big kernel lock, wake-up IPIs for idle cores
- [x] **0.8** Developer tools: ANSI terminal, `edit` with syntax highlighting, user heap + `malloc`, C library, Lua 5.4
- [ ] **0.8.x** virtio-net, TLS 1.3, touchpads (I²C HID)
- [ ] **0.9** Pipes, `fork`/`exec`, a C compiler on EnoaOS (TinyCC done)
- [ ] **0.10** Network and console outside the big kernel lock, Wi-Fi, graphical installer
- [ ] **1.0** Developer toolchain on EnoaOS: compiler, git, editor, Enoa Engine

The full plan is in [docs/ROADMAP.md](docs/ROADMAP.md).

## Contributing

Bug reports and ideas are welcome through
[issues](https://github.com/Paulie057/EnoaOS/issues). Pull requests are
accepted under the contribution terms in section 4 of the [LICENSE](LICENSE);
please read [CONTRIBUTING.md](CONTRIBUTING.md) and the
[Code of Conduct](CODE_OF_CONDUCT.md) first.

## Security

Please do **not** report vulnerabilities in public issues. Use GitHub's
private reporting as described in [SECURITY.md](SECURITY.md).

## License

Copyright © 2026 EnoaSoft. All rights reserved.

EnoaOS is distributed under the [EnoaSoft Source-Available License](LICENSE).
Third-party notices are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
"EnoaOS" and "EnoaSoft" are trademarks of EnoaSoft.

The first kernel build uses Git to fetch the pinned lwIP and BearSSL sources. See [VirtualBox networking](docs/VIRTUALBOX.md) for adapter settings and browser controls.
