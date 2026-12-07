#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
#
# Creates a VirtualBox VM for EnoaOS and attaches the installer ISO.
#   scripts/virtualbox-create-vm.sh [ISO] [VM_NAME] [DISK_GB]
# Works on Linux, macOS and Windows (Git Bash / WSL with VBoxManage.exe on PATH).
set -euo pipefail
ISO=${1:-build/enoaos-$(cat VERSION).iso}
VM=${2:-EnoaOS}
DISK_GB=${3:-8}
VBM=${VBOXMANAGE:-VBoxManage}
command -v "$VBM" >/dev/null || { echo "VBoxManage not found (install VirtualBox or set VBOXMANAGE)"; exit 1; }
[ -f "$ISO" ] || { echo "ISO not found: $ISO (run: make iso)"; exit 1; }

BASE=$("$VBM" list systemproperties | sed -n 's/^Default machine folder: *//p')
DISK="$BASE/$VM/$VM.vdi"

"$VBM" createvm --name "$VM" --ostype Other_64 --register
"$VBM" modifyvm "$VM" \
    --firmware efi \
    --memory 1024 --vram 32 --cpus 1 \
    --ioapic on --pae on --longmode on \
    --nic1 nat --nictype1 Am79C973 --cableconnected1 on \
    --graphicscontroller vmsvga \
    --keyboard ps2 --mouse ps2 \
    --audio-enabled off --usb off \
    --boot1 dvd --boot2 disk --boot3 none --boot4 none \
    --uart1 0x3F8 4 --uartmode1 file "$BASE/$VM/serial.log"
"$VBM" storagectl "$VM" --name SATA --add sata --controller IntelAhci --portcount 2 --bootable on
"$VBM" createmedium disk --filename "$DISK" --size $((DISK_GB * 1024)) --format VDI
"$VBM" storageattach "$VM" --storagectl SATA --port 0 --device 0 --type hdd --medium "$DISK"
"$VBM" storageattach "$VM" --storagectl SATA --port 1 --device 0 --type dvddrive --medium "$(cd "$(dirname "$ISO")" && pwd)/$(basename "$ISO")"

echo
echo "VM '$VM' created. Start it, type 'install' in the live system, choose disk 1,"
echo "then remove the ISO (Devices > Optical Drives > Remove disk) and run 'reboot'."
echo "Kernel log (COM1): $BASE/$VM/serial.log"
