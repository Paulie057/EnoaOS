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

## Next

### 0.5 Licensing
- Ed25519 signature verification (SHA-512 + curve arithmetic), tested against reference vectors.
- License key format: edition, licensee, seats, expiry, signed by the EnoaSoft key; offline verification.
- Editions Free / Personal / Business / EnoaSoft; `/etc/license`; `license` shell command.
- Free edition: "Activate EnoaOS" watermark in the bottom-right corner and upgrade reminders.
- Developer tool (`tools/`) to issue keys from a private key that never enters the repository.

### 0.6 Hardware
- SMP: AP start-up, per-CPU data with `swapgs`, spinlocks, scheduler per CPU.
- NVMe driver, USB: xHCI, HID keyboard and mouse, mass storage.
- SMAP/SMEP, guard pages, stack canaries in userspace.

### 0.7 Networking
- virtio-net and Intel e1000; Ethernet, ARP, IPv4, ICMP, UDP, TCP, DHCP, DNS.
- TLS 1.3 client.
- Online activation server protocol (seat counting for Business and EnoaSoft editions).

### 0.8 POSIX-like userspace
- libc port, `fork`/`exec`/`wait`, pipes, signals, environment variables.
- Terminal emulator and a userspace shell replacing the built-in one.
- File permissions and ownership (own file system, *EnoaFS*, with journaling).

### 0.9 Desktop and installer
- Compositor and window manager on the framebuffer; GPU drivers later (virtio-gpu first).
- Desktop with wallpaper (locked in the Free edition) and the license watermark.
- Graphical installer: disk partitioning, account creation, license key entry,
  optional components (Enoa Engine and bundled apps for the EnoaSoft edition).

### 1.0 Developer platform
- Ports: LLVM/clang, git, a code editor, Python.
- Runtimes for web development (JavaScript engine, then Node-compatible APIs).
- Enoa Engine and EnoaCore as native applications.
- Package manager and update service.

## Long term
- Android SDK and emulator support for mobile development.
- Vulkan-capable GPU drivers for game development.
- Secure Boot with an EnoaSoft-signed bootloader.
