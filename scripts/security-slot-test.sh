#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
# Dedicated opt-in guest test. Use only a fresh disposable image.
set -Eeuo pipefail
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
disk="$tmp/disk.img"
cp --reflink=auto "$1" "$disk"
fixtures=$2
out=$3
mkdir -p "$out"
for name in probe.txt defs9.bin defs10.bin defs11.bin foreign.bin bad.bin; do
    mcopy -i "$disk@@1M" "$fixtures/$name" "::/$name"
done
scenario=$'ci\nheslo1\nheslo1\nsecurity-slots\n\n{w:4}ci\nheslo1\n{w:5}{!sendkey ctrl-t}{w:1}console\n{w:1}'
scenario+=$'secdb status\n{log:15:EXPERIMENTAL_VOLATILE sequence=0 entries=0}secdb restore\n{log:15:NO_ELIGIBLE_SLOT}'
scenario+=$'secdb stage /defs9.bin\n{log:30:STAGED_READBACK_OK slot=A sequence=9 entries=1}secdb scan /probe.txt\n{log:15:DEFINITION_MATCH (22 bytes) sequence=9}'
scenario+=$'secdb stage /defs10.bin\n{log:30:STAGED_READBACK_OK slot=B sequence=10 entries=1}secdb scan /probe.txt\n{log:15:NO_KNOWN_MATCH (22 bytes) sequence=10}'
scenario+=$'secdb stage /foreign.bin\n{log:15:secdb: INVALID_SIGNATURE}secdb stage /bad.bin\n{w:2}secdb stage /defs9.bin\n{log:15:NON_NEWER_SEQUENCE}secdb status\n{log:15:EXPERIMENTAL_VOLATILE sequence=10 entries=1}'
scenario+=$'secdb stage /defs11.bin\n{log:30:STAGED_READBACK_OK slot=A sequence=11 entries=1}secdb scan /probe.txt\n{log:15:DEFINITION_MATCH (22 bytes) sequence=11}'
scenario+=$'shutdown\n{w:3}'
python3 scripts/qemu-scenario.py "$out/stage" --disk "$disk" --nic none --boot-wait 25 --end-wait 3 -- "$scenario"
test "$(grep -Fc 'secdb: INVALID_SIGNATURE' "$out/stage.serial.txt")" -eq 2
test "$(grep -Fc 'secdb: STAGED_READBACK_OK' "$out/stage.serial.txt")" -eq 3
mcopy -i "$disk@@1M" ::/etc/security-defs-a.bin "$tmp/a.bin"
mcopy -i "$disk@@1M" ::/etc/security-defs-b.bin "$tmp/b.bin"
cmp "$fixtures/defs11.bin" "$tmp/a.bin"
cmp "$fixtures/defs10.bin" "$tmp/b.bin"
for name in probe.txt defs9.bin defs10.bin defs11.bin foreign.bin bad.bin; do
    mcopy -i "$disk@@1M" "::/$name" "$tmp/after-$name"
    cmp "$fixtures/$name" "$tmp/after-$name"
done

# A second boot must restore the latest authenticated on-disk sequence.
login=$'ci\nheslo1\n{w:5}{!sendkey ctrl-t}{w:1}console\n{w:1}'
scenario="$login"$'secdb status\n{log:15:EXPERIMENTAL_VOLATILE sequence=0 entries=0}secdb restore\n{log:30:RESTORED_VOLATILE slot=A sequence=11 entries=1}secdb scan /probe.txt\n{log:15:DEFINITION_MATCH (22 bytes) sequence=11}shutdown\n{w:3}'
python3 scripts/qemu-scenario.py "$out/reboot" --disk "$disk" --nic none --boot-wait 25 --end-wait 3 -- "$scenario"

# Corrupt only the latest signed copy, offline on the synthetic test disk.
# Explicit recovery must choose the surviving B slot. This intentionally
# demonstrates the limitation of a boot-lifetime, not persistent, floor.
mcopy -o -i "$disk@@1M" "$fixtures/bad.bin" ::/etc/security-defs-a.bin
scenario="$login"$'secdb restore\n{log:30:RESTORED_VOLATILE slot=B sequence=10 entries=1}secdb scan /probe.txt\n{log:15:NO_KNOWN_MATCH (22 bytes) sequence=10}shutdown\n{w:3}'
python3 scripts/qemu-scenario.py "$out/recovery" --disk "$disk" --nic none --boot-wait 25 --end-wait 3 -- "$scenario"
mcopy -o -i "$disk@@1M" ::/etc/security-defs-a.bin "$tmp/a.bin"
mcopy -o -i "$disk@@1M" ::/etc/security-defs-b.bin "$tmp/b.bin"
cmp "$fixtures/bad.bin" "$tmp/a.bin"
cmp "$fixtures/defs10.bin" "$tmp/b.bin"
echo "PASS: opt-in definition staging, signature rejection, disk readback, reboot and surviving-slot recovery"
