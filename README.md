<div align="center">

# EnoaOS

**An independent operating system for developers. Built from the ground up by EnoaSoft.**

UEFI · x86-64 · C++20 · Aurora Desktop

[![CI](https://github.com/Paulie057/EnoaOS/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/Paulie057/EnoaOS/actions/workflows/ci.yml)
[![Source-available](https://img.shields.io/badge/license-source--available-orange)](LICENSE)
[![Version](https://img.shields.io/badge/version-0.8.0%20Genesis-blue)](VERSION)

[Česky](README.cs.md) · [Architecture](docs/ARCHITECTURE.md) · [Build guide](docs/BUILDING.md) · [Releases](https://github.com/Paulie057/EnoaOS/releases) · [Roadmap](docs/ROADMAP.md)

</div>

## About

EnoaOS is a native operating system for software development, games and everyday desktop productivity. It uses its own UEFI loader, C++ kernel, device drivers, system-call ABI and userspace rather than the Linux or Windows kernel. Third-party libraries retain their own licenses.

The goal is a complete developer workstation with native tooling, reliable hardware support and integrated development workflows. **0.8.0 Genesis** is the current development version, with Aurora as its evolving desktop environment. This is pre-alpha software, not a production-ready release.

> [!WARNING]
> The installer erases the selected target disk. Start with a VM. Physical tests should use a dedicated spare computer and expendable storage, with important drives disconnected. Live mode does not guarantee all attached disks are read-only.

> [!IMPORTANT]
> EnoaOS is source-available, not open source. Private non-commercial evaluation and contributions are permitted under [LICENSE](LICENSE). Commercial use, redistribution and derivative works require authorization as specified there.

## Current capabilities

This overview describes the implemented main baseline, not every experimental pull request.

| Area | Implementation |
|---|---|
| EnoaBoot | Native UEFI loader, validated ELF64 kernel, GOP, verified kernel/RAM disk loading and Secure Boot with EnoaSoft keys. |
| Kernel | x86-64, virtual memory, W^X/NX, ring-3 address spaces, SMP, preemptive scheduling and system calls. |
| Storage | AHCI, NVMe, GPT/MBR, VFS, FAT32 and exFAT read/write; firmware GPT identity for root selection. Native 4Kn GPT remains outstanding. |
| Networking | Selected wired Ethernet adapters, lwIP IPv4, DHCP/DNS, TCP, TLS 1.2 via BearSSL and HTTP/HTTPS tools. |
| Aurora | Retained windows, mouse/keyboard input, Start, taskbar, file manager, login, personalization and original artwork. |
| Development | ANSI terminal, syntax-aware editor, TinyCC, Lua 5.4, native C/C++ runtime and Enoa Studio. |
| Compatibility | Experimental native i386 and EWCL PE32 paths for limited Windows console fixtures; not general Windows or Linux compatibility. |
| Updates | Signed .enu packages, HTTPS channel, A/B system slots, fallback/rollback and separate signing keys. |
| Security | Protected system-file zones, read-only SHA-512 fixture scanner and a native Security center. No production antivirus, real-time protection or quarantine yet. |
| Accounts | First-boot setup, local accounts, Czech/US layouts and edition-aware licensing. |

## Native applications

| Application | What it does |
|---|---|
| Enoa Files | Home dashboard, profile folders, actual storage capacity, navigation and file operations. |
| Enoa Studio | Project files, editing, local preview, C/Lua workflows and project context. |
| EnoaK | Offline assistant for supported system and Studio actions; not a general cloud LLM. |
| Enoa Web | Experimental HTTP/HTTPS text reader, not a complete modern browser. |
| Enoa Security | Manual read-only fixture scanning and explicit result/status display. |
| Task Manager | Live CPU, RAM and thread statistics; no arbitrary process termination from the GUI yet. |
| Settings | Keyboard layout, independent desktop/login wallpaper presets and bounded 24-bit BMP import, subject to edition and administrator rules. |

**Aurora:** the [design specification](docs/DESKTOP_DIRECTION.md) links the approved visual references. Concepts are not screenshots of running software. Actual QEMU screenshots are published by [CI](https://github.com/Paulie057/EnoaOS/actions/workflows/ci.yml) in the `enoaos-desktop-current` artifact. Gemini reviews the synthetic gallery; its recommendations are advisory, not automatically applied.

## Build and run

Ubuntu 24.04 or equivalent Linux packages. The build downloads pinned third-party sources.

```sh
sudo apt install git make clang lld nasm python3-pil fonts-dejavu-core \
  espeak-ng mtools dosfstools gdisk qemu-system-x86 qemu-utils ovmf \
  xorriso python3-cryptography exfatprogs sbsigntool
git clone https://github.com/Paulie057/EnoaOS.git
cd EnoaOS
make
make run
```

| Command | Purpose |
|---|---|
| `make` | `build/enoaos.img` |
| `make run` | Boot the image in QEMU/OVMF. |
| `make iso` | Installer/live ISO in `build/`. |
| `make run-iso` | Boot ISO with a disposable virtual target disk. |
| `make update` | Development signed update package. |
| `make test` | Headless boot smoke test. |

First boot creates a local account, password and computer name with optional license activation. Keep your disk image to preserve data; `make clean` removes build outputs. See [BUILDING.md](docs/BUILDING.md) and [RELEASE.md](docs/RELEASE.md). Public development signing keys must not be used for production trust.

For VirtualBox, use a 64-bit guest, EFI enabled, 1 GiB RAM and an empty SATA disk. Follow [VIRTUALBOX.md](docs/VIRTUALBOX.md).

### Physical computers

Intel/AMD UEFI desktops and laptops are the intended target. QEMU and VirtualBox are development tools, not runtime dependencies. The [hardware guide](docs/HARDWARE.md) covers safe live boot and diagnostics; Secure Boot requires the proper trust configuration ([guide](docs/SECURE_BOOT.md)). Broad physical compatibility remains unverified. HDA discovery/reset is experimental; modern HDA playback, GPU acceleration, Wi-Fi, Bluetooth, I²C touchpads and laptop power management are unfinished.

### Explore the system

```text
help
files
settings
taskmgr
enoak pomoc
code /home/paulie/Projects/web
edit main.c
tcc -o hello hello.c
lua
security status
secscan /path/to/file
hwreport
update
```

Replace example paths with your own existing directories. Win/F1 opens Start, F2 Settings, F3 Files and Ctrl+T Terminal. Right-click Start or the taskbar for Task Manager and Settings.

## Architecture

```text
UEFI firmware
  └─ EnoaBoot
      └─ EnoaOS kernel (C++20)
          ├─ Memory, CPU, scheduler, processes and syscalls
          ├─ Drivers, VFS, networking and crypto
          ├─ Aurora shell, accounts, installer and updates
          └─ Native applications / experimental EWCL
```

| Directory | Purpose |
|---|---|
| boot/ | UEFI loader and boot verification |
| common/ | Shared ABI and format validation |
| kernel/ | Kernel subsystems, drivers and services |
| user/ | Native programs, libenoa and C library |
| rootfs/ | Files staged into the system image |
| tools/ | Build, signing and development tools |
| tests/, scripts/ | Host and guest integration tests |
| docs/ | Technical documentation and design references |

[Architecture](docs/ARCHITECTURE.md) · [Syscalls](docs/SYSCALLS.md)

## Engineering priorities

- Storage integrity, reliable boot and physical hardware diagnostics.
- Authenticated Security definitions, launch checks and recoverable quarantine without automatic destructive deletion.
- Native runtime and EWCL with verified API coverage.
- HD Audio, network drivers and laptop input/power support.
- Developer tools and eventual native Enoa Engine support.
- Aurora usability and visual refinement after the current functional work.

No general compatibility with Steam, Blender, VS Code or Enoa Engine is claimed. [Compatibility roadmap](docs/COMPATIBILITY_ROADMAP.md) · [Developer platform](docs/DEVELOPER_PLATFORM.md) · [Security design](docs/SECURITY_QUARANTINE.md)

## Testing

```sh
make test-desktop test-crypto test-license
make test-boot-volume test-security-scan
make test-install test-ab-update
make test-update-online
make test-usb test-pc test-smp test-exfat
```

CI runs host tests, guest boot/install/update tests, screenshot capture and modern emulated hardware profiles. VM success does not certify physical machines. Experimental changes remain outside main until relevant CI completes.

## Editions and contributions

Free, Osobní (Personal) and EnoaSoft editions use signed license documents. See [Licensing](docs/LICENSING.md). Repository evaluation rights and product-edition licensing are distinct; [LICENSE](LICENSE) is authoritative.

Report reproducible bugs in [Issues](https://github.com/Paulie057/EnoaOS/issues), with build revision, VM/hardware configuration and logs. See [CONTRIBUTING.md](CONTRIBUTING.md). Report vulnerabilities privately per [SECURITY.md](SECURITY.md).

---

<div align="center">

**EnoaOS · Developed by EnoaSoft**

Copyright © 2026 EnoaSoft. All rights reserved.

[License](LICENSE) · [Third-party notices](THIRD_PARTY_NOTICES.md) · [Changelog](CHANGELOG.md)

</div>
