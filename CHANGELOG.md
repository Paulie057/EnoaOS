# Changelog

All notable changes to EnoaOS are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[Semantic Versioning](https://semver.org/) (pre-1.0: minor versions may change the ABI).

## [Unreleased]

### Changed
- The desktop has its own folder `desktop/` (docs/DESKTOP_ARCHITECTURE.md, phase 1a):
  `kernel/drivers/console.cpp` is split into `core/`, `gfx/`, `term/`, `wm/`, `shell/` and
  `apps/` with shared state in `desktop/internal.h`; `window_stack.h` and `window_geometry.h`
  moved to `desktop/wm/`. No change in behaviour (screenshots are byte-identical).

### Added
- Desktop simulator for the PC: `make desktop-sim-win` (EnoaDesktop.exe for Windows) and
  `make desktop-sim-test` (headless scenario with screenshots).

## [0.9.0] - 2026-12-16

### Changed
- Windows-style desktop shell: the top bar and the floating dock are replaced by one taskbar
  along the bottom edge - Start on the left, pinned apps (Soubory, Terminál, Web, Studio) and
  buttons for every open window (click: focus, minimize or restore), tray with network,
  keyboard layout, clock and date, and a "show desktop" edge on the right.
- Start menu opens above the Start button: pinned apps, system shortcuts, the signed-in user,
  Odhlásit and Vypnout.
- Windows behave like on Windows: flat caption buttons (red close), double-click on the title
  maximizes/restores, dragging a maximized or snapped window restores it under the pointer,
  caption buttons of background windows act on the first click.
- Keyboard: the Windows key opens Start on release; Win+E Soubory, Win+D/Win+M show desktop,
  Win+Up maximize, Win+Down restore/minimize, Win+Left/Right snap, Alt+Tab / Alt+Shift+Tab
  window switcher, Alt+F4 close.

### Fixed
- `preview` listed the last directory entry over and over (end of directory was not detected).
- A full-screen program stopped with Ctrl+C (Studio, `edit`) no longer leaves its screen in the
  terminal.

### Added
- Aurora desktop: Start dashboard, redesigned glass sign-in, Windows-style Start and taskbar
  context menu, live Task Manager (Úlohy) and hardware-aware status tray, coordinated light
  application surfaces, unified glass panels and smoother factory ribbons.
- Retained window manager: z-ordered composition, focus, minimize/restore, maximize/restore
  within the work area, resizing from the right and bottom edges with a preview, and Enoa Snap
  (left/right halves, top-edge maximize, restore of the pre-drag bounds).
- Personalization: independent login and desktop themes, bounded BMP wallpaper import.
- Enoa Soubory: Aurora home dashboard with real profile folders and volume capacity, icon grid
  next to list view, Windows-style user profiles (`/Users/<name>` with Czech folder labels),
  quick access sidebar, live desktop icons from the profile with a context menu and dragging.
- Per-user recycle bin (Koš) and Temp: verified copies with original paths, restore with
  collision handling, confirmed empty-bin and Temp cleanup.
- Native applications in Program Files: `apps`, `appinstall`, architecture-aware installation
  (native x86_64 or x86 directory chosen from the validated ELF), launch by name.
- EnoaK, the offline Czech desktop assistant: its own window, safe system queries, Studio build
  context and confirmed settings actions; never runs arbitrary commands.
- Enoa Studio: project chooser with C, Lua, Web and empty templates, native builds and launch
  from the desktop and shell; startup HUD and welcome sound with a per-user opt-out.
- Experimental native i386 (32-bit) programs: compatibility-mode GDT entries, `run32`, a minimal
  `int 0x80` ABI with file descriptors and a freestanding i386 C SDK.
- Experimental Windows compatibility (EWCL): read-only PE32/PE32+ inspection, DLL and function
  import inventory (`peimports`), isolated PE mapping with base relocations and admin-only
  `runwin` for narrow PE32 console programs with a KERNEL32 subset (console, regular files,
  bounded `VirtualAlloc`/`VirtualFree`).
- Audio: Intel ICH AC97 PCM playback with safe DMA teardown and a WAV parser; Intel HD Audio
  discovery (controllers, codecs, widgets, pins, analog routes) and an opt-in emulated PCM DMA test.
- Storage: native 4Kn GPT discovery and read-only FAT32/exFAT on 4Kn media; exFAT entry-set,
  FAT-chain and initialized-length validation.
- Hardware inventory: read-only physical hardware report, PCIe capability and link inventory,
  ACPI platform profile and fixed power register inventory with the PM timer, modern Ethernet
  adapter classification and link/DHCP states, I²C HID framing and a bounded DesignWare I²C core.
- Enoa Security prototype: read-only SHA-512 signature scanner, native protection center,
  Ed25519-authenticated definition databases with experimental A/B slot staging.
- Scheduler CPU sampling (busy and idle ticks) and reproducible CPU/memory measurements;
  fewer idle GUI wake-ups.
- Control Center integration contract and short product codes (docs/CONTROL_CENTER.md).
- Updates from the EnoaOS release catalog (api.enoaos.com): `update channel stable|beta|dev`,
  catalog filtering (published `.enu`, x86_64, matching key, `min_version`), the catalog's
  `automatic_install` respected; contract in docs/UPDATE_API.md.
- Aktualizace window on the desktop (`aktualizace`, Nastavení -> Aktualizace systému): version,
  channel, check, download with progress, channel switch.
- Opt-in update result report (`update report on`): one anonymous POST per installed or rolled
  back update; off by default.
- `make release` writes release-catalog entries for the `.enu` and `.iso`; `make catalog-dev`.
- Compact icon dock with hover labels, a memory readout on the desktop, smoother wallpaper gradients
  and UTF-8 activation text.
- C compiler on EnoaOS: TinyCC 0.9.28 as `/bin/tcc` builds static EnoaOS
  programs from C, with headers, `crt1.o`, `libc.a` and `libtcc1.a` in
  `/lib/tcc`. Enoa Studio's Ctrl+R compiles and runs `.c` files.
  `make test-tcc`.
- libc POSIX layer: `open`/`read`/`write`/`lseek`/`close`, `getcwd`/`chdir`
  (new system calls 30 and 31), `stat`/`fstat`, `access`, `gettimeofday`,
  `realpath`, `setenv`/`environ`, `fdopen`/`fileno`, `inttypes.h`.
- The shell runs programs by path (`./hello`, `/src/tool`).

### Security
- Anti-rollback for kernels: boot signatures (format v2) carry the security
  version from `SECURITY_VERSION`; with Secure Boot, EnoaBoot keeps the
  highest confirmed version in a boot-services-only UEFI variable and
  refuses older, correctly signed kernels. Trial starts of updates never
  raise it.
- Verified boot with EnoaSoft's own keys: `BOOTX64.EFI` is signed for UEFI
  Secure Boot (`sbsign`, db key), EnoaBoot checks Ed25519 signatures of the
  kernel and the RAM disk with a boot key compiled into it and refuses them
  under Secure Boot (warns without it). `make release` also gates the boot
  and db keys and ships `EnoaSoft-SecureBoot-db.cer`. docs/SECURE_BOOT.md,
  `make test-secure-boot`.
- Updates that survive power loss: a package is written to the A/B slot that
  is not running (`/EnoaOS/slots/a|b`), read back and compared with the signed
  package, and only then offered to EnoaBoot, which tries it at most 3 times
  until the kernel confirms a good start; until then the previous system is
  untouched and starts again by itself. The boot state is kept in two copies
  with sequence number and CRC (`common/bootstate.h`). Space in the loader
  opens a menu with the previous system and diagnostics. `update rollback`
  switches back without copying files. `make test-ab-update` cuts the update
  off at every phase.
- Protected system data: programs (whoever started them), the shell's file
  commands and the file manager can no longer change boot files, the
  kernel, system programs, accounts, licenses, settings or update state.
  One gate in the VFS (`kernel/sys/fs_policy`), case-insensitive and on
  normalized paths; maintenance code grants itself a narrow scope for the
  time of the operation. Programs get `E_ACCES` (-13). `make test-protect`.
- Project domains are registered through `PROJECT_DOMAIN` (29) instead of
  programs writing `/etc/studio.domains`; system service names and
  localhost are refused. `localhost` now resolves to 127.0.0.1 offline.
- Update packages are verified with their own Ed25519 key (`UPDATE_PUBKEY`,
  development copy in `keys/dev/update/`), no longer with the license key; a
  package signed with the license key is rejected. Transition for systems up
  to 0.8.0 in docs/UPDATES.md.
- `make release` refuses development keys (recognised by fingerprint), a
  mismatched update key pair and one key for both jobs before building, and
  checks the ISO for embedded development keys. `package-web.py --release`
  does the same for the website. `make test-update-keys`.
- EnoaBoot validates `kernel.elf` before allocating or copying: header,
  program header table and every loaded segment inside the file, no
  overflow, `p_filesz <= p_memsz`, higher-half and non-overlapping segments,
  entry point in an executable segment, at most 256 MiB. A damaged kernel
  stops with a readable message instead of being started. `make test-boot-elf`.
- The loader sizes its memory-map buffer from the firmware map (it used to
  drop entries beyond 8 pages silently); the conversion is shared code
  tested on the host with 5000 descriptors.
- Start-up diagnostics: EnoaBoot numbers its phases `[EnoaBoot 1/8]` ..
  `[EnoaBoot 8/8]` (the last one on COM1 after ExitBootServices, with the
  number of regions handed over) and the kernel's first serial line
  acknowledges what it received (`[EnoaOS] prevzato od zavadece: mapa N
  oblasti, ...`). `make test-boot-diag`.

### Added
- Local project preview (from the `studio/local-preview` branch): loopback
  listeners (`NET_LISTEN` 27, `NET_ACCEPT` 28), project domains in
  `/etc/studio.domains` that resolve to 127.0.0.1 offline, Studio page
  templates and a graphical installer with a local account wizard.
- `preview` serves whole folders: index files, listings, content types,
  redirects, 404/400, request log, any port. `make test-preview`.

- Enoa Studio (`code FOLDER`): file tree, editor and live HTML preview side
  by side; per-project `studio.conf` with its own offline domain and port;
  starts or reuses the project's server; Ctrl+R runs Lua files or the
  project's `run` command. `make test-code`.
- Console font: box drawing, blocks, arrows, bullet, star and check marks.

### Changed
- `edit` and Studio share the editor component `user/lib/textedit`; HTML
  and CSS get syntax highlighting.
- `preview -q` runs without a request log and every response names the
  served folder in `X-Enoa-Root`.
- Loopback listeners queue up to 16 pending connections (was 1), so pages
  that load CSS, scripts and images in parallel work.

## [0.8.0] - 2026-12-08

Developer tools: EnoaOS can now be used to write and run code on the system itself.

### Added
- `edit`: full-screen text editor with syntax highlighting (C/C++, JavaScript/
  TypeScript, Python, Lua, Rust, Go, shell, JSON, Makefile, Markdown), line
  numbers, auto-indent, find, go to line, cut/paste/duplicate line, undo,
  UTF-8 cursor movement and CRLF preservation. `make test-edit`.
- Lua 5.4.7 (MIT, pinned release commit, built at build time): `lua` starts a
  REPL with line editing and history, `lua file.lua` runs a script; `require`
  searches `/lib/lua` and the current directory. 18 files of the official Lua
  test suite pass on EnoaOS. `make test-lua`.
- C library in `user/libc` for ported C code: buffered `stdio` (files, seek,
  `tmpfile`, `printf` family with `%g`/`%e`/`%a`), `stdlib` (`strtod` with hex
  floats, `qsort`), `string`, `ctype`, `math` (x87 extended precision),
  `setjmp`, `time`, `errno`, `locale`, `signal`.
- Terminal: ANSI/VT100 escape sequences (cursor movement and positioning,
  erasing, save/restore, cursor visibility, 16/256/true-colour foreground and
  background, bold, reverse) and VT100 key sequences for arrows, Home/End,
  Insert/Delete and PgUp/PgDn. Attributes are reset when a program exits.
- System calls `TTY_SIZE` (24), `BRK` (25) and `SEEK` (26); `READ_CHAR` takes
  a flag for non-blocking reads (`E_AGAIN`).
- Per-process heap (up to 1 GiB) with `malloc`/`free`/`calloc`/`realloc` and
  `new`/`delete` in `libenoa`; `memtest` exercises the allocator.

### Changed
- User stacks are 1 MiB (were 64 KiB).
- `libenoa`'s `printf` supports the C99 conversions, flags, width and
  precision (including `*`), and floating point formats.

## [0.7.7] - 2026-12-08

### Changed
- File system calls (open, read, write and close on files, stat, readdir,
  mkdir, unlink) run without the big kernel lock, on all cores at once.
  `Mutex` is now safe on several CPUs (spinlock + `wait_unlocking`), the VFS
  mount table has its own lock and operations pin their mount, the CMOS clock
  has its own lock.
- Unmounting waits for operations in flight; reading or writing an open file
  whose drive was pulled returns an error instead of using freed memory.
- Idle cores are woken by a RESCHEDULE IPI when work arrives, instead of at
  their next 10 ms tick; `cpu` counts the wake-ups.
- `open` with `O_CREATE` succeeds when another process created the file a
  moment earlier.

### Added
- `par N file`: N processes write, re-read and delete files at once
  and verify every byte; part of `make test-smp`.

## [0.7.6] - 2026-12-08

### Changed
- Fine-grained locking: the scheduler (run queue, wait queues, sleepers),
  the timer tick, idle loops, the page allocator and the heap have their own
  spinlocks and run on all CPU cores at once. The big kernel lock now belongs
  to a thread: kernel threads, device interrupts and most system calls still
  take it, `sleep`, `yield`, `getpid` and `uptime` do not.
- A thread that needs the big lock is only scheduled when the lock is free,
  so cores run other work instead of spinning: lock waits during a test run
  fell from about a million to a few hundred, and syscall-heavy programs
  scale like pure computation.
- The current thread is read through GS in one instruction (safe across
  migration between CPUs); the reaper takes the big lock only when a thread
  has exited.

### Added
- `par N sys`: the parallel benchmark with a system call every 200 iterations.

## [0.7.5] - 2026-12-07

### Added
- **All CPU cores.** Application processors start through INIT-SIPI-SIPI and
  a real-mode-to-long-mode trampoline; each core gets its own GDT/TSS,
  double-fault stack, LAPIC timer, syscall MSRs and per-CPU data reached
  through GS (`swapgs` on every ring change). A big kernel lock keeps kernel
  code on one core at a time while user programs run in parallel; idle cores
  and their timer ticks only try the lock. `cpu` lists the cores and their
  load; `smp=off` in `\EnoaOS\boot.cfg` keeps one core.
- **exFAT** read and write (`kernel/fs/exfat.cpp`): allocation bitmap, FAT
  chains and contiguous files, entry-set checksums, name hashes through the
  volume's up-case table, Unicode names, growing directories. USB drives with
  exFAT are mounted under `/media` like FAT32.
- `par N` benchmark (parallel speed-up), `tools/exfat-image.py` (independent
  exFAT writer/checker for tests), `make test-exfat` (checked by fsck.exfat)
  and `make test-smp` (four cores), both in CI. All QEMU tests accept
  `ENOA_SMP=N`.

### Changed
- `timer::uptime_ms` uses the TSC after the first second.
- Kernel thread stacks are documented as 64 KiB (since 0.7.0).

## [0.7.4] - 2026-12-07

### Added
- USB hubs: USB 2 and USB 3 hubs, nested up to five levels, route strings,
  transaction translators for low/full-speed devices behind high-speed hubs,
  port power, reset and hot-plug, recursive removal of everything behind an
  unplugged hub.
- USB mass storage (bulk-only transport, SCSI): flash drives and USB disks as
  block devices `usbN`, 512 B to 4 KiB sectors, READ/WRITE(10) and (16), stall
  and reset recovery; FAT32 partitions are mounted under `/media/<partition>`
  and unmounted when the drive is pulled.
- `usb` shows the device tree (`port 5.3.2`) with the disk name or hub size.
- `make test-usb` covers a hub tree with keyboard, mouse, nested hub and flash
  drive, writing to the drive, a 4 KiB-sector drive and unplugging at runtime.

### Changed
- The xHCI driver keeps a per-controller lock: block I/O runs in the caller's
  thread while the usbd thread handles enumeration and input.

## [0.7.3] - 2026-12-07

Real PCs and laptops.

### Added
- xHCI (USB 3) host controller driver: BIOS handoff, command/event/transfer
  rings, root-port enumeration and hot-plug, USB keyboards (HID boot
  protocol, software key repeat, same layouts and shortcuts as PS/2) and USB
  mice; `usb` command.
- NVMe driver: admin and I/O queues, namespaces as `nvmeXnY`, 512 B and
  4 KiB sectors (read-modify-write), cache flush; the installer targets NVMe.
- Intel 82574L and I217/I218/I219 support in the Intel Ethernet driver;
  new Realtek RTL8169/8168/8111/8101 driver. Unsupported network chips are
  named by PCI ID in `net`.
- Bootloader: native-resolution mode choice on real hardware (VMs keep
  1280x800), optional `\EnoaOS\boot.cfg`, an "EnoaOS" firmware boot entry for
  installed systems (not for USB drives).
- `disktest DISK` to verify a disk driver without losing data.
- `make test-usb` (no PS/2, USB keyboard and mouse, hot-plug) and `make
  test-pc` (USB-stick boot, install onto NVMe next to a foreign FAT32 disk,
  4 KiB NVMe, boot entry, reboot), both in CI; Intel 82574L in
  `make test-network`. Hardware guide `docs/HARDWARE.md`.

### Fixed
- AHCI ports left untouched by fast-boot firmware are spun up (COMRESET), so
  SATA disks are found when booting from a USB drive.
- The root file system is the FAT32 volume that holds EnoaOS, not the first
  FAT32 volume (Windows EFI partitions, data drives).
- `reboot` and keyboard start-up no longer hang on PCs without a PS/2
  controller; reset via the ACPI reset register, then port 0xCF9.

## [0.7.2] - 2026-12-07

### Added
- Network system calls for programs: `NET_CONNECT` (TCP, or TLS 1.2 with
  certificate validation), `NET_RESOLVE`, `NET_PING`, `NET_INFO`; socket fds
  work with `READ`/`WRITE`/`CLOSE` and close automatically when a process
  exits. New error codes (`E_NETDOWN`, `E_TIMEDOUT`, `E_CONNREFUSED`,
  `E_NOHOST`, `E_TLS`, ...) and `enoa::error_text`.
- `ping HOST [-c N]` (ICMP echo over lwIP's raw API, microsecond timing) and
  `fetch [-i] URL [FILE]` (HTTP/HTTPS download) as user programs.
- The shell runs programs from `/bin` by name, without `run`.
- `make test-sockets`, run in CI.

### Fixed
- A refused TCP connection is reported as refused instead of interrupted.

## [0.7.1] - 2026-12-07

### Added
- Online update channel: `channel.json` over HTTPS (default
  `https://enoasoft.cz/enoaos/channel.json`, `UPDATE_CHANNEL_URL` /
  `/etc/update-channel`), streamed download with size limit, SHA-256 and
  Ed25519 verification, staged as `/system/update/pending.enu` and installed
  by the pre-login updater with backup and rollback.
- `update check`, `update online`, `update policy off|notify|auto`; background
  check (`updated`) every 24 hours and a login notice for new versions.
- HTTP client downloads to files and follows `https://` redirects; small JSON
  reader shared by activation and updates.
- `make test-update-online` (wrong hash, foreign signature, download, install
  after reboot), run in CI.

### Changed
- Larger TCP window and buffers plus a 2 ms network poll: HTTPS downloads are
  roughly ten times faster on the polled NICs.

## [0.7.0] - 2026-12-07

### Added
- AMD PCnet driver (PCnet-PCI II / PCnet-FAST III), the default NIC of
  VirtualBox; a common NIC interface picks Intel e1000 or PCnet automatically.
- HTTPS: TLS 1.2 client on BearSSL (pinned upstream commit, MIT), certificate
  validation against the Mozilla roots in `/system/ssl/ca-bundle.pem` plus
  `/etc/ssl/extra-ca.pem`; `/etc/hosts`; Enoa Web and `http` open `https://` URLs.
- Blocking TCP stream API and an HTTP/1.0 client (GET/POST) for kernel services.
- Online license activation: machine fingerprint, Ed25519-signed activation
  tokens (`/etc/activation`), 14-day grace period, background renewal
  (`activationd`), `license online`, seat release on `license remove`.
- Reference activation server (`server/activation`): seat counting in SQLite,
  revocation, admin commands, Dockerfile, deployment guide.
- `make test-online` (HTTPS + two-machine activation over PCnet) and PCnet in
  `make test-network`; both run in CI.

### Changed
- Kernel thread stacks grew to 64 KiB for TLS handshakes.

## [0.6.5]

- Redesigned the desktop header with live network details, keyboard layout and UTC clock.
- Added antialiased Enoa icons and four launchable desktop shortcuts.
- Added the Intel 82540EM driver, DHCP, DNS and an HTTP text browser with links and history.
- Added a guest-to-host HTTP transfer test and browser/desktop interaction tests.

## [Unreleased]

- Local HTML preview server, loopback listener and accept syscalls, and offline project hostnames.
- Graphical bilingual setup, local first-boot accounts and a visual HTML project wizard.

### Added
- Upload-ready Czech product website, real download metadata, SHA-256 checksums
  and a static channel.json generated from verified update packages in CI.
- Aurora desktop ribbons, rounded panels, soft layered shadows and larger
  sign-in typography with a native user avatar.
- Graphical sign-in screen and pre-login splash for locally staged, signed
  updates; documented the planned EnoaSoft HTTPS channel contract.
- Working Start menu (Win/F1) and system Settings (F2), keyboard navigation,
  terminal launch, logout/shutdown and saved keyboard/wallpaper settings.
- Developer platform milestones for native tools, Enoa Engine and VS Code.
- Czech QWERTZ keyboard by default, AltGr and dead accents; persistent `keymap
  cz|us`, login-safe Ctrl+Alt+C/U, UTF-8 terminal input and Latin Extended-A font.
- Initial keyboard-operated desktop with wallpaper, panel and Enoa Terminal;
  retained output when hidden, `desktop`, `terminal`, `console` and Ctrl+T/Ctrl+D.
- Host-side desktop framebuffer tests in CI (`make test-desktop`).
- Czech `licence` alias for `license`.

### Changed
- Product editions are Free, Osobni and EnoaSoft. Retired ID 2 is rejected;
  EnoaSoft stays at ID 3 to preserve existing signed licenses.

### Fixed
- Standard UEFI loader-data allocations avoid firmware bugs handling private
  memory types during ExitBootServices; loader data remains reserved in PMM.
- ISO installation test accepts its interleaved command-line arguments.
- Documented 64-bit EFI and SATA requirements for VirtualBox.

## [0.6.0] - 2026-12-06

### Added
- Installer / live ISO (`make iso`): UEFI El Torito image, bootable in
  VirtualBox, QEMU and from USB (isohybrid GPT).
- EnoaBoot 0.2 loads an optional RAM disk (`\EnoaOS\initrd.img`); the kernel
  runs the live system from it (`ram0`).
- `install`: GPT partitioning (protective MBR, primary + backup headers,
  CRC32), FAT32 formatting in the kernel, copying the system; or an in-place
  upgrade that keeps `/etc`, `/home` and `/apps`.
- Signed system updates: `.enu` package format, `tools/enoa-update.py`,
  `make update`, shell `update` (status, check, apply, rollback) with backups
  in `/system/backup`.
- `/etc/os-release`, build version from the `VERSION` file.
- VFS mount table (more than one file system, `/mnt`).
- `make run-iso`, `make vdi`, `make test-install`; CI runs the full
  ISO → install → first boot → update → rollback scenario.
- `scripts/virtualbox-create-vm.sh`, `scripts/qemu-scenario.py`,
  `docs/VIRTUALBOX.md`, `docs/UPDATES.md`.

### Fixed
- Kernel objects are rebuilt when `VERSION` changes.

## [0.5.0] - 2026-12-06

### Added
- SHA-512 and Ed25519 signature verification in the kernel, tested against
  RFC 8032 and pyca/cryptography (`make test-crypto`, CI job).
- Offline license keys (edition, licensee, seats, expiry, ID) with `ENOA-…`
  Base32 encoding; `/etc/license`; editions Free, Personal, Business, EnoaSoft.
- `tools/enoa-license.py` (keygen, issue, verify, pubkey) and a public
  development key pair in `keys/dev`; `make LICENSE_PUBKEY=…` for release builds.
- Free edition: "Activate EnoaOS" watermark in the bottom-right corner and an
  upgrade reminder at login; edition shown in the status bar.
- Wallpapers (gradient themes, `wallpaper`), unlocked from the Personal edition.
- App bundles in `/system/bundles`, installed to `/apps` (`bundles`); the
  EnoaSoft bundle with the `enoa` hub, offered by the installer for the EnoaSoft edition.
- First-boot wizard asks for a license key (typed or `.lic` file).
- Syscall `LICENSE_INFO`; programs in `/apps/*` can be started by name.
- `printf` in libenoa supports left alignment.

### Changed
- The console keeps a cell grid and can repaint itself (wallpapers, overlay).

## [0.4.1] - 2026-12-04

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

[Unreleased]: https://github.com/Paulie057/EnoaOS/compare/v0.9.0...HEAD
[0.9.0]: https://github.com/Paulie057/EnoaOS/compare/v0.8.0...v0.9.0
[0.6.0]: https://github.com/Paulie057/EnoaOS/compare/v0.5.0...v0.6.0
[0.5.0]: https://github.com/Paulie057/EnoaOS/compare/v0.4.1...v0.5.0
[0.4.1]: https://github.com/Paulie057/EnoaOS/compare/v0.4.0...v0.4.1
[0.4.0]: https://github.com/Paulie057/EnoaOS/compare/v0.3.0...v0.4.0
[0.3.0]: https://github.com/Paulie057/EnoaOS/compare/v0.2.0...v0.3.0
[0.2.0]: https://github.com/Paulie057/EnoaOS/compare/v0.1.0...v0.2.0
[0.1.0]: https://github.com/Paulie057/EnoaOS/releases/tag/v0.1.0

## 0.6.2

- PS/2 mouse with IRQ12, bounded event queue, software cursor and panel clicks.
- Enoa Soubory: real directory navigation, keyboard selection, bounded text preview.
- Visible login keyboard layout and mouse decoder tests.

## 0.6.3

- Draggable retained terminal and file windows.
- Explorer toolbar, folder/document icons, sidebar and clipped status text.
- Inline folder creation and streaming file copy with exclusive destination creation.
- Host tests for window dragging and refusing existing copy destinations.

## 0.6.4

- Centered adaptive app dock and card launcher with separate power controls.
- Active app indicators, shared icons and reserved space under draggable windows.
- Launcher dismissal restores the previous window; uncluttered desktop.
- Responsive dock and launcher tests across nine display sizes.
