#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
# Fresh installed profile, native application install, old app compatibility.
set -euo pipefail
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
disk="$tmp/disk.img"
cp --reflink=auto "$1" "$disk"
# Simulate a pre-existing /apps package on the disposable image only.
mcopy -i "$disk@@1M" ::/bin/hello "$tmp/hello"
mdir -i "$disk@@1M" ::/apps >/dev/null 2>&1 || mmd -i "$disk@@1M" ::/apps
mmd -i "$disk@@1M" ::/apps/legacydemo
mcopy -i "$disk@@1M" "$tmp/hello" ::/apps/legacydemo/legacyhello
scenario=$'ci\nheslo1\nheslo1\napps-pc\n\n{w:3}ci\nheslo1\n{w:3}{!sendkey ctrl-t}{w:1}'
scenario+=$'appinstall devhello /bin/hello\n{w:1}apps\nappinstall devhello /bin/hello\nappinstall ../escape /bin/hello\n'
scenario+=$'echo invalid > Desktop/invalid.txt\nappinstall invalid Desktop/invalid.txt\n{w:1}devhello\n{w:1}native\n{w:1}run "/Program Files/devhello/devhello"\n{w:1}quoted\n{w:1}legacyhello\n{w:1}legacy\n{w:1}rm "/Program Files/devhello/devhello"\n{w:1}'
python3 scripts/qemu-scenario.py "$tmp/session" --disk "$disk" \
    --ovmf-code "$2" --ovmf-vars "$3" --nic none --boot-wait 20 --end-wait 3 -- "$scenario"
log="$tmp/session.serial.txt"
for label in 'appinstall: /Program Files/devhello/devhello' 'appinstall devhello: uz existuje' \
    'appinstall invalid: neplatny argument' 'Vitej v EnoaOS, native!' \
    'Vitej v EnoaOS, quoted!' 'Vitej v EnoaOS, legacy!' 'chranena systemova data'; do
    grep -Fq "$label" "$log" || { cat "$log"; exit 1; }
done
mcopy -i "$disk@@1M" "::/Program Files/devhello/devhello" "$tmp/installed"
cmp "$tmp/hello" "$tmp/installed"
mdir -i "$disk@@1M" "::/Program Files (x86)" >/dev/null
mdir -i "$disk@@1M" ::/ProgramData >/dev/null
if mdir -i "$disk@@1M" "::/Program Files/invalid" >/dev/null 2>&1; then
    echo "Invalid executable installed"; exit 1
fi
echo "PASS: native package paths, quoted execution, legacy compatibility, protection and byte-identical installation"
