#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
# Capture actual guest AC97 output. Use only a disposable copy of the disk.
set -euo pipefail
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cp --reflink=auto "$1" "$tmp/disk.img"
out=$4
mkdir -p "$(dirname "$out")"
scenario=$'ci\nheslo1\nheslo1\naudio-pc\n\n{w:3}ci\nheslo1\n{w:10}{!sendkey ctrl-t}{w:1}audio\n{w:1}intro off\n{w:1}audio test\n{w:10}audio\n'
python3 scripts/qemu-scenario.py "$tmp/session" --disk "$tmp/disk.img" \
    --ovmf-code "$2" --ovmf-vars "$3" --nic none --audio-wav "$tmp/capture.wav" \
    --boot-wait 20 --end-wait 2 -- "$scenario"
cp "$tmp/session.serial.txt" "$out.serial.txt"
grep -Fq 'Audio AC97: prehrano' "$out.serial.txt"
test "$(grep -Fc 'Audio AC97: prehrano' "$out.serial.txt")" -ge 2
python3 - "$tmp/capture.wav" "$out.wav" <<'PY'
import array, math, sys, wave
with wave.open(sys.argv[1], "rb") as f:
    assert f.getsampwidth() == 2 and f.getnframes() > f.getframerate()
    raw = f.readframes(f.getnframes())
    samples = array.array("h", raw)
    if sys.byteorder != "little":
        samples.byteswap()
    peak = max(abs(s) for s in samples)
    active = sum(abs(s) > 40 for s in samples)
    assert peak > 100 and active > f.getframerate() // 2, (peak, active)
    print("Guest PCM capture:", f.getframerate(), "Hz,", peak, "peak,", active, "active samples")
import shutil
shutil.copyfile(sys.argv[1], sys.argv[2])
PY
echo "PASS: actual guest welcome and manual AC97 PCM playback"
