# Running EnoaOS on a real PC or laptop

EnoaOS targets physical Intel/AMD x86-64 desktops and laptops with UEFI firmware. QEMU and VirtualBox are development/test tools, not runtime dependencies. The driver support table describes implemented code and emulated coverage; broad physical compatibility is not yet verified.

> [!WARNING]
> Installing **erases the whole target disk**. Try the live system from the USB
> drive first on a spare computer, preferably with important disks disconnected. Live root is in RAM, but removable storage can be mounted read/write; do not assume a live boot makes every attached disk read-only.

## Requirements

- 64-bit x86 CPU (Intel or AMD), 1 GB RAM or more
- UEFI firmware (any PC from about 2012 on). Legacy BIOS / CSM boot is not
  supported; the ISO shows how to switch when started that way.
- **Secure Boot off**: EnoaOS is not signed by Microsoft yet.

## Supported hardware

| Area | Supported | Not yet |
|---|---|---|
| Graphics | UEFI GOP framebuffer on any GPU; native resolution up to 1920×1200 | GPU acceleration, resolution change at runtime, external monitor hot-plug |
| USB | xHCI (USB 3) controllers, all PCs since ~2015; hubs (USB 2 and USB 3, nested up to 5 levels, hubs in monitors and keyboards); hot-plug | older EHCI/OHCI-only machines, USB audio, webcams, Bluetooth |
| Keyboard / mouse | USB keyboards and mice, also behind hubs; PS/2 keyboard and mouse, including the internal keyboard of most laptops | I²C touchpads |
| Storage | NVMe SSDs (512 B and 4 KiB sectors), SATA disks (AHCI), USB flash drives and USB disks (FAT32 and exFAT partitions mounted under `/media`, read and write) | installing onto 4 KiB-sector or USB disks, NTFS drives, RAID / Intel RST mode |
| Network | Intel I217/I218/I219, 82574L, PRO/1000; Realtek RTL8111/8168/8169/8101; AMD PCnet | Wi-Fi, Realtek RTL8125 (2.5 GbE), Intel I225/I226 |
| CPU | all cores (up to 16): programs run in parallel; the kernel itself runs on one core at a time | hyper-threading awareness, CPU frequency scaling |
| Power | ACPI power-off, reset | sleep, battery status, CPU frequency scaling |

Tested in QEMU on emulated modern hardware (`make test-pc`, `make test-usb`):
xHCI, nested USB hubs, USB keyboards, mice and drives (512 B and 4 KiB sectors,
unplugged at runtime), NVMe, Intel 82574L, a machine without a PS/2
controller and a boot from a USB flash drive. QEMU only emulates full-speed
USB 1.1 hubs; high-speed hubs with transaction translators and USB 3 hubs
follow the specification but are verified on real hardware only. **Realtek** and **Intel I219** drivers are written from the
datasheets: they cannot be emulated, so reports from real machines are welcome.

## Trying it from a USB flash drive

1. Download `enoaos-X.Y.Z.iso` from the [releases](https://github.com/Paulie057/EnoaOS/releases).
2. Write it to a USB drive (this erases the drive):
   - Windows: [Rufus](https://rufus.ie), choose **DD image mode** when asked
   - Linux / macOS: `sudo dd if=enoaos-X.Y.Z.iso of=/dev/sdX bs=4M conv=fsync`
3. In the firmware setup (usually F2, Del or F10 at power-on) turn **Secure Boot
   off** only on a dedicated test machine if necessary. Do not change Intel RST/VMD/AHCI on an existing Windows installation casually: it may stop booting or require BitLocker recovery. Preserve the recovery key and use a spare test disk.
4. Open the boot menu (usually F12, F11, F8 or Esc) and pick the **UEFI** entry
   of the USB drive.
5. EnoaOS starts as a live system from RAM. Check `usb`, `disks`, `net` and the
   desktop.
6. Do not install on a daily-driver PC yet. On an isolated sacrificial disk only, `install` is the explicit destructive operation. Verify the target model and capacity, keep all valuable disks disconnected, then follow the installer. On first installed boot the loader adds an **EnoaOS** firmware entry.

Optional `\EnoaOS\boot.cfg` on the EFI partition:

```text
resolution=1920x1080     # exact mode, if the firmware offers it
resolution=native        # the largest mode, even above 1920x1200
smp=off                  # use only the first CPU core
```

## When something does not work

| Symptom | What to check |
|---|---|
| The machine does not boot the USB drive | Secure Boot off; choose the **UEFI:** entry; rewrite the drive in DD mode |
| "EnoaBoot" appears, then the screen stays black | write down the last line; try `resolution=1280x720` in `boot.cfg` |
| Keyboard does nothing | try another port, or plug it straight into the PC instead of a monitor or KVM switch; `usb` lists what was found (also usable from a PS/2 or laptop keyboard) |
| A USB stick is not in `/media` | FAT32 and exFAT are supported, NTFS is not; `disks` shows whether the stick itself was found |
| Freezes or crashes that do not happen in a VM | add `smp=off` to `\EnoaOS\boot.cfg` to run on one core, and report the machine |
| `install` finds no disk | firmware SATA mode is RAID/RST: switch to AHCI (Windows needs preparation before that) |
| `net` says the adapter is not supported | it prints the PCI ID of the network chip: please report it |

Useful commands for a report: `lspci`, `usb`, `disks`, `net`, `acpi`, `cpu`, `mem`.
`disktest DISK` writes and verifies a few test patterns near the end of a disk
and puts the original data back: it confirms that the disk driver works on that
machine. Please open an issue with the output and the PC or laptop model.

## Physical hardware readiness milestone

Physical targets are the product; emulated CI is a repeatable regression lab. The new `hwreport` command prints version, live/installed mode, GOP resolution, NX availability, CPU model and online core count, ACPI summary, memory/heap stats, PCI function IDs and class codes, whole-disk capacity and sector size, xHCI and AC97 readiness. It is read-only and omits hardware serial numbers, account names, network addresses and file contents; review the output before sharing. Capture it and the exact device model/firmware version from a spare PC and attach to a hardware issue. It does not certify any device as fully supported.

The PCI inventory now holds 256 functions and reports overflow instead of silently ignoring it. PCI word writes use a 16-bit I/O transaction instead of rewriting adjacent status bits. The kernel no longer falls back to arbitrary FAT32 as root. It probes for the selected EnoaOS kernel path, refuses missing or multiple candidates and does not continue normal boot after a failed live RAM-root mount. This is a conservative safety guard, not authenticated disk identification: pass a UEFI partition identity/GPT GUID from EnoaBoot in a future boot-protocol revision. The QEMU modern-PC installation test now compares the unrelated SATA disk byte-for-byte. The new hardware-profile test covers emulated Intel/SATA/PS2 and AMD/NVMe/USB-only variants and duplicate-root refusal. These new changes await CI; no physical-machine test has been performed in this development session.

### QEMU upgrade

Previous CI log: QEMU 8.2.2 (Ubuntu 24.04 package 1:8.2.2+ds-0ubuntu1.20), OVMF 2024.02. Upstream stable release 11.1.4 dated 2026-11-28 (https://www.qemu.org/download/). Keep baseline Ubuntu 24.04 CI. New hardware-modern.yml uses the Ubuntu 26.04 LTS container with distribution-maintained QEMU 10+ (10.2.1 series at the time of writing), logs exact versions and runs hardware profiles plus modern USB/NVMe installation. It is not a switch to upstream 11.1.4 and its actual package/firmware compatibility still needs CI validation. No QEMU components are part of the installed OS.

### Physical test matrix (not yet verified)

| Target | First acceptance checks | Missing work |
|---|---|---|
| Intel desktop | UEFI/GOP, AHCI/NVMe, USB keyboard and mouse, wired Ethernet | accelerated GPU, modern audio |
| AMD desktop | UEFI/GOP, multicore, NVMe, USB, Ethernet | GPU, IOMMU/modern interrupt coverage |
| Intel laptop | live boot, internal/external input, NVMe, firmware shutdown | I2C HID touchpad, Wi-Fi, battery/charging, thermal and suspend |
| AMD laptop | same laptop acceptance checks | same power/input/network gaps |

Prioritize safe disk selection and diagnostics, then Intel/AMD HDA, modern Ethernet (2.5 GbE), Wi-Fi, I2C HID, ACPI battery/thermal/power management and finally accelerated graphics. GOP framebuffer is not a full graphics driver; AC97 in QEMU is not modern laptop audio. Real graphics support is necessary for Blender and Steam. No destructive tests on production disks. Do not run disktest on a valuable disk: power loss or a driver bug can corrupt data even if it normally restores the original sectors.
