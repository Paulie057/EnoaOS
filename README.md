<div align="center">

# EnoaOS

**A developer operating system built from scratch by EnoaSoft.**
Own UEFI bootloader · own x86-64 kernel in C++20 · own drivers · own userspace

[![CI](https://github.com/Paulie057/EnoaOS/actions/workflows/ci.yml/badge.svg)](https://github.com/Paulie057/EnoaOS/actions/workflows/ci.yml)
[![License: Source-Available](https://img.shields.io/badge/license-source--available-orange)](LICENSE)
![Version](https://img.shields.io/badge/version-0.4%20%22Genesis%22-blue)
![Arch](https://img.shields.io/badge/arch-x86__64-lightgrey)
![Firmware](https://img.shields.io/badge/boot-UEFI-lightgrey)
![Language](https://img.shields.io/badge/C%2B%2B-20-informational)

[Česky](README.cs.md) · [Architecture](docs/ARCHITECTURE.md) · [Building](docs/BUILDING.md) · [Syscalls](docs/SYSCALLS.md) · [Roadmap](docs/ROADMAP.md) · [Changelog](CHANGELOG.md)

<img src="docs/images/shell-0.4.png" alt="EnoaOS 0.4: first-boot setup, login, shell, a Mandelbrot renderer and a background animation running as user processes" width="860">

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
Free, Personal, Business and EnoaSoft editions, and first-class integration
of EnoaSoft tools such as **Enoa Engine**.

Today it is an early but real operating system: it boots on UEFI machines,
manages memory and processes, reads and writes a FAT32 disk, runs isolated
user programs and has local user accounts.

## Features

| Area | What works today |
|---|---|
| **Boot** | `EnoaBoot`, a UEFI application written without gnu-efi: GOP video mode, ELF64 kernel loader, 4-level page tables (HHDM + higher-half kernel), memory map hand-off |
| **Memory** | Bitmap physical allocator · own page tables with no identity map · W^X kernel sections + NX · kernel heap (`kmalloc`, `new`/`delete`) · per-process address spaces |
| **CPU & interrupts** | GDT/TSS with IST stack for double faults · 256-vector IDT · ACPI (MADT, FADT, S5 power-off) · Local APIC timer · IOAPIC · legacy PIC disabled · FPU/SSE state saved on every switch |
| **Scheduling** | Preemptive round-robin (50 ms slices) · kernel threads · sleep · wait queues · mutexes · dead-thread reaper |
| **Userspace** | Ring 3 processes · `syscall`/`sysret` · ELF loader · arguments + working directory · file descriptors · a crashing process never takes the kernel down · Ctrl+C / `kill` |
| **Storage** | PCI enumeration · AHCI SATA driver (DMA) · GPT and MBR partitions · FAT32 **read and write** with long file names and timestamps · VFS |
| **System** | CMOS real-time clock · SHA-256 · RDRAND entropy · local user accounts (`/etc/passwd`, salted and stretched hashes) · first-boot setup · login |
| **Shell** | `ls cd pwd cat mkdir rm touch cp echo >` · `run bg ps kill` · `disks lspci acpi cpu mem` · `whoami users useradd passwd logout` · `date uptime reboot shutdown` |
| **Programs** | `hello`, `note`, `cat`, `ls`, `mandel`, `bounce`, `primes`, `fputest`, `spawner`, `crash`, built against `libenoa` |

## Quick start

### Requirements

Ubuntu 24.04 / Debian 12 (other Linux distributions work with equivalent packages):

```sh
sudo apt install clang lld nasm python3-pil fonts-dejavu-core \
                 mtools dosfstools gdisk qemu-system-x86 ovmf
```

### Build and run

```sh
git clone https://github.com/Paulie057/EnoaOS.git
cd EnoaOS
make            # builds build/enoaos.img (64 MiB GPT disk image)
make run        # boots it in QEMU with OVMF; the serial log goes to your terminal
make test       # headless boot smoke test (the same one CI runs)
```

On first boot EnoaOS asks for a user name, password and computer name, then
shows the login prompt. Everything is stored on the disk image, so it
persists across reboots (`make clean` gives you a fresh image).

### Real hardware

Write `build/enoaos.img` to a USB drive (this **erases** the drive), disable
Secure Boot and boot the stick in UEFI mode:

```sh
sudo dd if=build/enoaos.img of=/dev/sdX bs=4M conv=fsync
```

Real-hardware support is limited to what the drivers cover: UEFI GOP
framebuffer, PS/2 or USB-legacy keyboard, AHCI SATA. NVMe and USB storage
are on the roadmap.

More options (debugging with GDB, custom OVMF paths, toolchain notes) are in
[docs/BUILDING.md](docs/BUILDING.md).

## Using the system

```text
paulie@devbox /home/paulie > help                     # all commands
paulie@devbox /home/paulie > ls /bin                  # installed programs
paulie@devbox /home/paulie > run hello                # a ring-3 program that reads the keyboard
paulie@devbox /home/paulie > bg bounce                # graphics animation in the background
paulie@devbox /home/paulie > run note todo.txt        # append lines to a file
paulie@devbox /home/paulie > echo text > file.txt     # write files from the shell
paulie@devbox /home/paulie > run fputest              # three processes doing SSE math at once
paulie@devbox /home/paulie > ps                       # threads and processes
paulie@devbox /home/paulie > disks                    # disks, partitions, file system
```

Writing your own program takes one C++ file in `user/` and one line in the
`Makefile`; see [docs/SYSCALLS.md](docs/SYSCALLS.md#writing-a-program).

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
  sys/                 user accounts
  lib/                 printf, strings, crypto, locks
  shell.cpp            built-in shell
user/                libenoa runtime + programs installed to /bin
rootfs/              files copied into the root of the disk image
tools/               build helpers (font generator)
scripts/             smoke test and developer scripts
docs/                architecture, build guide, syscall reference, roadmap
```

## Editions and licensing

EnoaOS will ship in four editions. Licensing is verified with license keys
signed by EnoaSoft (Ed25519, verifiable offline) plus online activation that
enforces the number of seats.

| | Free | Personal | Business | EnoaSoft |
|---|:---:|:---:|:---:|:---:|
| Full operating system | ✓ | ✓ | ✓ | ✓ |
| "Activate EnoaOS" watermark and upgrade reminders | ✓ | – | – | – |
| Custom desktop wallpaper | – | ✓ | ✓ | ✓ |
| Seats | 1 | 1 | per contract | e.g. 10 |
| Enoa Engine and bundled apps in the installer | – | – | – | ✓ |

Details and the technical design are in [docs/LICENSING.md](docs/LICENSING.md).
License checks are not implemented yet; see the [roadmap](docs/ROADMAP.md).

## Roadmap

- [x] **0.1** UEFI bootloader, kernel console, GDT/IDT, physical memory, shell
- [x] **0.2** Virtual memory, heap, ACPI/APIC, preemptive multitasking, ring-3 processes
- [x] **0.3** FPU/SSE, PCI, AHCI, GPT, FAT32, VFS, programs loaded from disk
- [x] **0.4** FAT32 write, real-time clock, user accounts, first-boot setup, login
- [ ] **0.5** Licensing: Ed25519 keys, editions, watermark
- [ ] **0.6** SMP, NVMe, USB (xHCI, HID, mass storage)
- [ ] **0.7** Networking: virtio-net/e1000, TCP/IP, DNS, TLS, online activation
- [ ] **0.8** libc port, terminal, pipes, `fork`/`exec`
- [ ] **0.9** Graphical desktop, window manager, installer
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
