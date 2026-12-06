# Running EnoaOS in VirtualBox

EnoaOS ships as an **installer / live ISO** (`enoaos-X.Y.Z.iso`). Booting it
starts a live system from RAM; the `install` command puts EnoaOS on the
virtual hard disk.

## Requirements

- VirtualBox 7.x (6.1 works too)
- The ISO from a GitHub release or built with `make iso` (`build/enoaos-X.Y.Z.iso`)

## Option A: script (fastest)

```sh
make iso
scripts/virtualbox-create-vm.sh build/enoaos-0.6.0.iso EnoaOS 8
```

Creates a VM named *EnoaOS* with an 8 GB disk and the ISO attached. Start it from
the VirtualBox window.

## Option B: by hand in the VirtualBox GUI

| Setting | Value | Why |
|---|---|---|
| Type / version | **Other** / **Other/Unknown (64-bit)** | |
| Memory | **1024 MB** (512 MB minimum) | the live system runs from RAM |
| System → Motherboard → **Enable EFI** | **on** | EnoaOS boots only with UEFI |
| System → Motherboard → I/O APIC | **on** | required for interrupts |
| Display → Graphics controller | **VMSVGA**, 32 MB | |
| Storage → controller | **SATA (AHCI)**: hard disk on port 0, optical drive with the ISO on port 1 | EnoaOS has an AHCI driver; IDE/NVMe disks are not supported yet |
| Hard disk | new VDI, dynamic, **8 GB** (≥ 100 MB) | |
| Keyboard / mouse | PS/2 (default) | |
| Audio, USB | off | not supported yet |

Optional: Serial Ports → Port 1 → enable, mode *Raw File* → the full kernel
log is written to that file.

## Installing

1. Start the VM. EnoaBoot loads the kernel and the RAM disk; the live system starts.
2. Type `install`, pick disk **1**, type **ANO** to confirm.
3. When it says *Hotovo*, remove the ISO
   (*Devices → Optical Drives → Remove disk from virtual drive*) and type `reboot`.
4. On the first start from disk EnoaOS asks for a user name, password,
   computer name and an optional license key, then shows the login prompt.

## Updating a VirtualBox installation

- **From a newer ISO:** attach it, boot it, run `install`, choose the disk and
  **[a] aktualizovat**. System files are replaced; accounts, license, `/home`
  and `/apps` stay.
- **From an update package:** copy `enoaos-X.Y.Z.enu` onto the disk and run
  `update apply /enoaos-X.Y.Z.enu`, then `reboot`. See [UPDATES.md](UPDATES.md).
  Until networking lands (0.7), the easiest way to get a file into the VM is to
  put it on the ISO, or to write it with `mcopy` while the VM is off:
  `VBoxManage clonemedium disk EnoaOS.vdi /tmp/enoaos.img --format RAW`, then
  `mcopy -i /tmp/enoaos.img@@1M file.enu ::/` and convert back.

## Ready-made disk instead of installing

`make vdi` builds `build/enoaos-X.Y.Z.vdi` with EnoaOS already installed
(64 MB). Attach it as the SATA hard disk and skip the ISO.

## Troubleshooting

| Symptom | Fix |
|---|---|
| "No bootable medium" / EFI shell | Enable EFI in System → Motherboard; make sure the ISO is attached |
| EFI is enabled but the ISO says `Not Found` | Select **Other/Unknown (64-bit)**, not the 32-bit **Other/Unknown**. EnoaOS ships `BOOTX64.EFI`, which requires 64-bit firmware. Attach the disk and ISO to SATA (AHCI). |
| `install`: no SATA disk found | The hard disk must be on the **SATA** controller, not IDE or NVMe |
| Panic "IOAPIC nenalezen" | Enable I/O APIC |
| Very small text or wrong resolution | Use VMSVGA; EnoaOS picks the largest mode up to 1280×800 |
| Keyboard does not react | Click into the VM window; keep the PS/2 keyboard |
