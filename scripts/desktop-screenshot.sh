#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
# Capture a fresh installed session, using a disposable copy of the build disk.
set -euo pipefail
disk=$1
code=$2
vars=$3
out=$4
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cp --reflink=auto "$disk" "$tmp/desktop.img"
mkdir -p "$(dirname "$out")"
# Capture the desktop and then the open file manager; terminal remains behind.
scenario=$'demo\nlocalpass\nlocalpass\nenoa-dev\n\n{w:3}demo\nlocalpass\n{w:3}'
scenario+=
scenario+=$'{!sendkey ctrl-t}{w:1}ls\n{w:1}files\n{w:2}'
python3 scripts/qemu-scenario.py "$tmp/current" --disk "$tmp/desktop.img" \
    --ovmf-code "$code" --ovmf-vars "$vars" --nic none --boot-wait 20 --end-wait 4 -- "$scenario"
cp "$tmp/current.serial.txt" "$out.serial.txt"
grep -Fq 'Ahoj demo!' "$out.serial.txt"
grep -Fq '/Users/demo' "$out.serial.txt"
grep -Fq 'Desktop' "$out.serial.txt"
grep -Fq 'Projects' "$out.serial.txt"
grep -Fq 'Workspace' "$out.serial.txt"
grep -Fq 'notes.txt' "$out.serial.txt"
test -s "$tmp/current.png"
test -s "$tmp/plain.ppm"
python3 - "$tmp/plain.ppm" "$out-plain.png" <<'PY'
from PIL import Image
import sys
Image.open(sys.argv[1]).save(sys.argv[2])
PY
cp "$tmp/current.png" "$out.png"
echo "PASS: QEMU developer desktop screenshots: $out.png and $out-plain.png"
{!sendkey ctrl-t}{w:1}mkdir Desktop/Workspace\n{w:1}echo EnoaOS developer notes > Desktop/notes.txt\n{w:1}ls Desktop\n{w:1}desktop\n{w:2}'
scenario+="{!screendump $tmp/plain.ppm}{w:1}"
scenario+=$'{!sendkey ctrl-t}{w:1}ls\n{w:1}files\n{w:2}'
python3 scripts/qemu-scenario.py "$tmp/current" --disk "$tmp/desktop.img" \
    --ovmf-code "$code" --ovmf-vars "$vars" --nic none --boot-wait 20 --end-wait 4 -- "$scenario"
cp "$tmp/current.serial.txt" "$out.serial.txt"
grep -Fq 'Ahoj demo!' "$out.serial.txt"
grep -Fq '/Users/demo' "$out.serial.txt"
grep -Fq 'Desktop' "$out.serial.txt"
grep -Fq 'Projects' "$out.serial.txt"
test -s "$tmp/current.png"
test -s "$tmp/plain.ppm"
python3 - "$tmp/plain.ppm" "$out-plain.png" <<'PY'
from PIL import Image
import sys
Image.open(sys.argv[1]).save(sys.argv[2])
PY
cp "$tmp/current.png" "$out.png"
echo "PASS: QEMU developer desktop screenshots: $out.png and $out-plain.png"
