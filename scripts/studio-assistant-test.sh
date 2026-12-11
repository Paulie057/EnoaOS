#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
# Native project launch, C build and Assistant handoff on a disposable disk.
set -euo pipefail
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
disk="$tmp/disk.img"
cp --reflink=auto "$1" "$disk"
out=$4
mkdir -p "$(dirname "$out")"
scenario=$'ci\nheslo1\nheslo1\nstudio-pc\n\n{w:3}ci\nheslo1\n{w:3}{!sendkey ctrl-t}{w:1}'
scenario+=$'studio new c demo\n{w:8}'
scenario+="{!screendump $tmp/studio.ppm}{w:1}"
scenario+=$'{!sendkey ctrl-r}{w:18}\n{w:2}{!sendkey ctrl-q}{w:2}assistant projekt\n{w:1}assistant verze\n{w:1}studio new c demo\n{w:1}assistant\n{w:1}projekt\n{w:2}'
python3 scripts/qemu-scenario.py "$tmp/session" --disk "$disk" \
    --ovmf-code "$2" --ovmf-vars "$3" --nic none --boot-wait 20 --end-wait 3 -- "$scenario"
cp "$tmp/session.serial.txt" "$out.serial.txt"
for label in 'Studio: /Users/ci/Projects/demo' 'Hello from Enoa Studio!' \
    'C build 0 | run 0' 'Projekt: /Users/ci/Projects/demo' 'studio: uz existuje' 'Enoa Assistant: Používáš EnoaOS'; do
    grep -Fq "$label" "$out.serial.txt" || { tail -c 8000 "$out.serial.txt"; exit 1; }
done
mtype -i "$disk@@1M" ::/Users/ci/Projects/demo/main.c | grep -F 'Hello from Enoa Studio!'
mtype -i "$disk@@1M" ::/Users/ci/Projects/demo/.enoa-studio-status | grep -F 'C build 0 | run 0'
python3 - "$tmp/studio.ppm" "$out-studio.png" <<'PY'
from PIL import Image
import sys
Image.open(sys.argv[1]).save(sys.argv[2])
PY
cp "$tmp/session.png" "$out-assistant.png"
echo "PASS: Studio project creation, C build/run, non-overwrite and Assistant build context"
