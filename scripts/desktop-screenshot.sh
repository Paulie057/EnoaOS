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
python3 scripts/qemu-scenario.py "$out" --disk "$tmp/desktop.img" \
    --ovmf-code "$code" --ovmf-vars "$vars" --nic none --boot-wait 20 --end-wait 4 -- \
    $'demo\nlocalpass\nlocalpass\nenoa-dev\n\n{w:3}demo\nlocalpass\n{w:3}{!sendkey ctrl-t}{w:1}ls\n{w:1}files\n{w:1}{!sendkey ctrl-t}{w:1}'
grep -Fq 'Ahoj demo!' "$out.serial.txt"
grep -Fq '/Users/demo' "$out.serial.txt"
test -s "$out.png"
echo "PASS: QEMU developer desktop screenshot: $out.png"
