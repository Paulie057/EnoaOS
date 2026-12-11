#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
#
# End-to-end test of the installer and updater, the way VirtualBox runs EnoaOS:
#   1. boot the ISO (CD on the AHCI controller) with an empty 2 GiB SATA disk
#   2. install, 3. boot the disk and create the first account,
#   4. apply a signed update package, 5. roll it back.
# usage: scripts/install-test.sh ISO UPDATE.enu OVMF_CODE OVMF_VARS
set -euo pipefail
ISO=${1:?iso}; ENU=${2:?enu}; CODE=${3:?ovmf code}; VARS=${4:?ovmf vars}
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
RUN="python3 scripts/qemu-scenario.py --ovmf-code $CODE --ovmf-vars $VARS"
check() { if grep -qF "$2" "$W/$1.serial.txt"; then echo "  ok    $2"; else echo "  FAIL  $2"; echo "---- $1 ----"; cat "$W/$1.serial.txt"; exit 1; fi; }

qemu-img create -f raw "$W/disk.img" 2G >/dev/null
$RUN "$W/a" --disk "$W/disk.img" --cdrom "$ISO" --boot-wait 20 --end-wait 30 -- $'install text\n{w:3}1\n{w:1}ANO\n'
check a "VFS: / = ram0"
check a "[4/4] konfigurace"
check a "Hotovo za"

mcopy -o -i "$W/disk.img@@1M" "$ENU" ::/update.enu
$RUN "$W/b" --disk "$W/disk.img" --boot-wait 15 --end-wait 6 -- \
     $'ci\nheslo1\nheslo1\nci-vm\n\n{w:3}ci\nheslo1\n{w:3}pwd\nls\n{w:2}update apply --force /update.enu\n{w:5}update rollback\n'
check b "VFS: / = sata0p1"
check b "prvni spusteni"
check b "Ahoj ci!"
check b "/Users/ci"
for folder in Desktop Documents Downloads Projects Pictures Music Videos Trash Temp AppData; do
    check b "$folder"
done
check b "podpis EnoaSoft OK"
check b "Aktualizovano na"
check b "Obnovena verze"
echo "install test passed"
