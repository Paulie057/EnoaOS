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
scenario=$'demo\nlocalpass\nlocalpass\nenoa-dev\n\n{w:3}demo\nlocalpass\n{w:3}'
scenario+=$'{!sendkey ctrl-t}{w:1}mkdir Desktop/Workspace\n{w:1}echo EnoaOS developer notes > Desktop/notes.txt\n{w:1}ls Desktop\n{w:1}desktop\n{w:2}'
scenario+="{!screendump $tmp/plain.ppm}{w:1}"
scenario+=
scenario+=\n{w:2}'
python3 scripts/qemu-scenario.py "$tmp/current" --disk "$tmp/desktop.img" \
    --ovmf-code "$code" --ovmf-vars "$vars" --nic none --boot-wait 20 --end-wait 4 -- "$scenario"
cp "$tmp/current.serial.txt" "$out.serial.txt"
for label in 'Ahoj demo!' '/Users/demo' Desktop Projects Workspace notes.txt Trash Temp; do
    grep -Fq "$label" "$out.serial.txt"
done
test -s "$tmp/current.png"
test -s "$tmp/plain.ppm"
grep -Fq "intro: off" "$out.serial.txt"
mtype -i "$tmp/desktop.img@@1M" ::/Users/demo/AppData/intro.conf | grep -Fx off
python3 - "$tmp/plain.ppm" "$out-plain.png" <<'PY'
from PIL import Image
import sys
Image.open(sys.argv[1]).save(sys.argv[2])
PY
cp "$tmp/current.png" "$out.png"
# The preview is the same renderer as the authenticated welcome, with no audio.
if test -s "$tmp/welcome.ppm"; then
    python3 - "$tmp/welcome.ppm" "$out-welcome.png" <<'PY'
from PIL import Image
import sys
im = Image.open(sys.argv[1]).convert("RGB")
if im.getpixel((0,0)) == (12,32,48):
    im.save(sys.argv[2])
else:
    print("Welcome preview capture missed the animation; no screenshot published.")
PY
fi
echo "PASS: QEMU developer desktop screenshots: $out.png and $out-plain.png"
{!sendkey ctrl-t}{w:1}intro off\n{w:1}intro\n{w:1}intro preview\n{w:0.20}'
scenario+="{!screendump $tmp/welcome.ppm}{w:2}"

scenario+=$'{!sendkey ctrl-t}{w:1}ls\n{w:1}files icons\n{w:2}'
python3 scripts/qemu-scenario.py "$tmp/current" --disk "$tmp/desktop.img" \
    --ovmf-code "$code" --ovmf-vars "$vars" --nic none --boot-wait 20 --end-wait 4 -- "$scenario"
cp "$tmp/current.serial.txt" "$out.serial.txt"
for label in 'Ahoj demo!' '/Users/demo' Desktop Projects Workspace notes.txt Trash Temp; do
    grep -Fq "$label" "$out.serial.txt"
done
test -s "$tmp/current.png"
test -s "$tmp/plain.ppm"
python3 - "$tmp/plain.ppm" "$out-plain.png" <<'PY'
from PIL import Image
import sys
Image.open(sys.argv[1]).save(sys.argv[2])
PY
cp "$tmp/current.png" "$out.png"
echo "PASS: QEMU developer desktop screenshots: $out.png and $out-plain.png"
ls\n{w:1}files icons\n{w:2}'
python3 scripts/qemu-scenario.py "$tmp/current" --disk "$tmp/desktop.img" \
    --ovmf-code "$code" --ovmf-vars "$vars" --nic none --boot-wait 20 --end-wait 4 -- "$scenario"
cp "$tmp/current.serial.txt" "$out.serial.txt"
for label in 'Ahoj demo!' '/Users/demo' Desktop Projects Workspace notes.txt Trash Temp; do
    grep -Fq "$label" "$out.serial.txt"
done
test -s "$tmp/current.png"
test -s "$tmp/plain.ppm"
python3 - "$tmp/plain.ppm" "$out-plain.png" <<'PY'
from PIL import Image
import sys
Image.open(sys.argv[1]).save(sys.argv[2])
PY
cp "$tmp/current.png" "$out.png"
echo "PASS: QEMU developer desktop screenshots: $out.png and $out-plain.png"
{!sendkey ctrl-t}{w:1}intro off\n{w:1}intro\n{w:1}intro preview\n{w:0.20}'
scenario+="{!screendump $tmp/welcome.ppm}{w:2}"

scenario+=$'{!sendkey ctrl-t}{w:1}ls\n{w:1}files icons\n{w:2}'
python3 scripts/qemu-scenario.py "$tmp/current" --disk "$tmp/desktop.img" \
    --ovmf-code "$code" --ovmf-vars "$vars" --nic none --boot-wait 20 --end-wait 4 -- "$scenario"
cp "$tmp/current.serial.txt" "$out.serial.txt"
for label in 'Ahoj demo!' '/Users/demo' Desktop Projects Workspace notes.txt Trash Temp; do
    grep -Fq "$label" "$out.serial.txt"
done
test -s "$tmp/current.png"
test -s "$tmp/plain.ppm"
python3 - "$tmp/plain.ppm" "$out-plain.png" <<'PY'
from PIL import Image
import sys
Image.open(sys.argv[1]).save(sys.argv[2])
PY
cp "$tmp/current.png" "$out.png"
echo "PASS: QEMU developer desktop screenshots: $out.png and $out-plain.png"
