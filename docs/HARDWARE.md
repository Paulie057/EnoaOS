# Running EnoaOS on a real PC or laptop

EnoaOS boots on ordinary x86-64 PCs with UEFI firmware. This page lists what
works, how to try it from a USB flash drive and what to send when something
does not work.

> [!WARNING]
> Installing **erases the whole target disk**. Try the live system from the USB
> drive first; it changes nothing on the computer.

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
   off**; on machines with Intel RST set the SATA/NVMe mode to **AHCI** only if
   you plan to install.
4. Open the boot menu (usually F12, F11, F8 or Esc) and pick the **UEFI** entry
   of the USB drive.
5. EnoaOS starts as a live system from RAM. Check `usb`, `disks`, `net` and the
   desktop.
6. To install: `install`, choose the disk (`nvme0n1` or `sata0`), confirm with
   `ANO`, remove the drive and `reboot`. On first start the loader adds an
   **EnoaOS** entry to the firmware boot menu.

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
