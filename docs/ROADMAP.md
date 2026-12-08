# Roadmap

Další plán pro Studio, mobilní buildy a plochu je v [roadmapě Enoa Studio](STUDIO_ROADMAP.cs.md).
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

### 1.0 Developer platform
- Ports: LLVM/clang, git, Python; web runtimes (Lua and `edit` exist since 0.8.0).
- Enoa Engine and EnoaCore as native applications; package manager.

## Long term
- Android SDK and emulator support for mobile development.
- Vulkan-capable GPU drivers for game development.
- Secure Boot with an EnoaSoft-signed bootloader.
