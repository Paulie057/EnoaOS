# Changelog

All notable changes to EnoaOS are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[Semantic Versioning](https://semver.org/) (pre-1.0: minor versions may change the ABI).

## [Unreleased]

### Added
- Source-available license, third-party notices, contributor guide, code of
  conduct, security policy, documentation in `docs/`.
- GitHub Actions CI: build and headless boot smoke test; issue and PR templates.
- `make test` and `make help`; SPDX copyright headers in all sources.

## [0.4.0] - 2026-12-04

### Added
- FAT32 write support: cluster allocation, writing, truncation, creating files
  and directories with long file names, deletion, timestamps, FSInfo updates.
- VFS open flags (`create`, `trunc`, `append`), `write`, `mkdir`, `unlink`.
- CMOS real-time clock, SHA-256, RDRAND entropy source.
- Local user accounts in `/etc/passwd` with salted, stretched hashes,
  first-boot setup wizard, login, `logout`, `passwd`, `useradd`, home directories.
- Syscalls `MKDIR`, `UNLINK`, `TIME`; `OPEN` takes flags.
- Shell: `mkdir`, `rm`, `touch`, `cp`, `echo > file`, `echo >> file`, `date`,
  `whoami`, `users`, quoted paths.
- Program `note`.

### Changed
- **ABI:** `WRITE` takes a file descriptor (`1`/`2` = console); file
  descriptors returned by `OPEN` start at 3.

## [0.3.0] - 2026-12-04

### Added
- FPU/SSE state saved on every context switch; userspace may use SSE.
- PCI enumeration, AHCI SATA driver, block device layer, GPT/MBR partitions.
- Read-only FAT32 with long file names, VFS, per-process file descriptors and
  working directory, syscalls `OPEN`, `READ`, `CLOSE`, `STAT`, `READDIR`.
- Programs are loaded from `/bin` on disk and receive arguments.
- Programs `cat`, `ls`, `mandel`, `fputest`; shell `ls`, `cd`, `pwd`, `cat`, `disks`, `lspci`.

### Changed
- The disk image is a GPT disk with a FAT32 EFI System Partition.

## [0.2.0] - 2026-12-04

### Added
- Virtual memory manager: own page tables, identity map removed, W^X kernel, NX.
- Kernel heap with `operator new`/`delete`.
- ACPI (MADT, FADT, S5 power-off), Local APIC timer, IOAPIC; PIC disabled.
- Preemptive scheduler, kernel threads, sleep, wait queues.
- Ring-3 processes, `syscall`/`sysret`, ELF loader, process isolation, Ctrl+C and `kill`.
- `libenoa` and programs `hello`, `bounce`, `primes`, `crash`, `spawner`.

## [0.1.0] - 2026-12-04

### Added
- EnoaBoot UEFI bootloader: GOP, ELF64 loading, paging, boot info.
- Kernel: framebuffer console, serial log, GDT/TSS, IDT with panic screen,
  bitmap physical memory manager, PIC, PIT, PS/2 keyboard, interactive shell.

[Unreleased]: https://github.com/Paulie057/EnoaOS/compare/v0.4.0...HEAD
[0.4.0]: https://github.com/Paulie057/EnoaOS/compare/v0.3.0...v0.4.0
[0.3.0]: https://github.com/Paulie057/EnoaOS/compare/v0.2.0...v0.3.0
[0.2.0]: https://github.com/Paulie057/EnoaOS/compare/v0.1.0...v0.2.0
[0.1.0]: https://github.com/Paulie057/EnoaOS/releases/tag/v0.1.0
