#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
#
# A modern PC in QEMU: no PS/2 controller (USB keyboard only), the system disk
# is NVMe and a second SATA disk carries a foreign FAT32 partition (like a
# Windows EFI partition or a data drive) that must not become the root.
#   1. boot the ISO written to a USB flash drive, install to the NVMe disk
#      typed on the USB keyboard
#   2. boot the NVMe disk, create the first account, check root and devices
# usage: scripts/pc-test.sh ISO OVMF_CODE OVMF_VARS
set -euo pipefail
ISO=${1:?iso}; CODE=${2:?ovmf code}; VARS=${3:?ovmf vars}
W=$(mktemp -d); trap '[ "${KEEP:-}" ] || rm -rf "$W"' EXIT
RUN="python3 scripts/qemu-scenario.py --ovmf-code $CODE --ovmf-vars $VARS --usb --no-ps2"
check() { if grep -qF "$2" "$W/$1.serial.txt"; then echo "  ok    $2"; else echo "  FAIL  $2"; echo "---- $1 ----"; cat "$W/$1.serial.txt"; exit 1; fi; }

qemu-img create -f raw "$W/nvme.img" 2G >/dev/null
qemu-img create -f raw "$W/data.img" 64M >/dev/null
qemu-img create -f raw "$W/k4.img" 64M >/dev/null
sgdisk -n 1:2048:0 -t 1:0700 "$W/data.img" >/dev/null
mformat -i "$W/data.img@@1M" -F -v DATA ::
echo "cizi data" > "$W/note.txt"; mcopy -i "$W/data.img@@1M" "$W/note.txt" ::/note.txt
cp "$W/data.img" "$W/data-original.img"

cp "$ISO" "$W/stick.img"                       # like dd / Rufus (DD mode) to a flash drive
$RUN "$W/a" --disk "$W/data.img" --nvme "$W/nvme.img" --usb-stick "$W/stick.img" --boot-wait 24 --end-wait 30 -- $'install text\n{w:3}2\n{w:1}ANO\n'
check a "VFS: / = ram0"
check a "nvme0n1"
check a "Hotovo za"

$RUN "$W/b" --vars-persist "$W/vars.fd" --disk "$W/data.img" --nvme "$W/nvme.img" --nvme4k "$W/k4.img" --boot-wait 16 --end-wait 3 -- \
     $'ci\nheslo1\nheslo1\nmodern-pc\n\n{w:3}ci\nheslo1\n{w:4}usb\n{w:1}disks\n{w:1}disktest nvme1n1\n{w:3}'
check b "VFS: / = nvme0n1p1"
# New firmware-aware kernels skip i8042 entirely; older kernels probe it.
# Both branches must prove the USB-only configuration rather than require
# a specific legacy mouse diagnostic.
if ! grep -Eq 'i8042: skipped \((firmware absent|unresponsive)\)|PS/2 mys: nenalezena' "$W/b.serial.txt"; then
    echo "  FAIL  no PS/2 absence diagnostic"; cat "$W/b.serial.txt"; exit 1
fi
echo "  ok    PS/2 controller absent or skipped"
if grep -Fq 'PS/2 mys: pripravena' "$W/b.serial.txt"; then
    echo "  FAIL  unexpected PS/2 mouse"; exit 1
fi
check b "ci@modern-pc /Users/ci > usb"
check b "klavesnice"
check b "sata0p1"
check b "nvme1n1: test disku prosel (sektor 4096 B)"
check b "Zaznam EnoaOS pridan do UEFI"

# second boot: the entry exists, no duplicate; reboot works without PS/2
$RUN "$W/c" --vars-persist "$W/vars.fd" --disk "$W/data.img" --nvme "$W/nvme.img" --boot-wait 16 --end-wait 8 -- $'ci\nheslo1\n{w:4}reboot\n' 2> "$W/c.err"
check c "Ahoj ci!"
if grep -qF "Zaznam EnoaOS pridan" "$W/c.serial.txt"; then echo "  FAIL  duplicate boot entry"; exit 1; fi
echo "  ok    boot entry not duplicated"
if grep -qF "[qemu exited]" "$W/c.err"; then echo "  ok    reboot without a PS/2 controller"; else echo "  FAIL  reboot hung"; exit 1; fi
cmp "$W/data-original.img" "$W/data.img"
echo "  ok    foreign disk preserved byte-for-byte"
echo "pc test passed"
