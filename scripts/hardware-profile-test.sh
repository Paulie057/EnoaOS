#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
# Emulated hardware profiles only; never use actual host block devices.
set -Eeuo pipefail
image=$1; code=$2; vars=$3; out=$4
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$out"
qemu-system-x86_64 --version | tee "$out/qemu-version.txt"
for profile in intel amd; do
    cp --reflink=auto "$image" "$tmp/$profile.img"
    args=(--disk "$tmp/$profile.img" --cpu-model Nehalem --smp 2 --mem 1024 --nic e1000)
    if [[ $profile == amd ]]; then
        args=(--nvme "$tmp/$profile.img" --cpu-model Opteron_G3 --smp 4 --mem 2048 --nic e1000e --usb --no-ps2 --hda)
    fi
    scenario=$'ci\nheslo1\nheslo1\nhardware-pc\n\n{w:4}ci\nheslo1\n{w:5}{!sendkey ctrl-t}{w:1}hwreport\n{w:3}'
    scenario+= --ovmf-code "$code" --ovmf-vars "$vars" \
        --boot-wait 25 --end-wait 2 "${args[@]}" -- "$scenario"
    log="$out/$profile.serial.txt"
    grep -Fq '=== ENOA HARDWARE REPORT v1 ===' "$log"
    grep -Fq '=== END ENOA HARDWARE REPORT ===' "$log"
    grep -Eq 'PCI functions=[1-9][0-9]* omitted=0' "$log"
    grep -Eq 'DISK (sata0|nvme0n1) capacity_mib=[1-9][0-9]* logical_sector=512' "$log"
    grep -Fq 'VFS: GPT boot partition identity available' "$log"
    if [[ $profile == intel ]]; then
        grep -Fq 'GenuineIntel' "$log"
        grep -Fq 'HDA controllers=0' "$log"
        grep -Fq 'HDA: no controller' "$log"
    else
        grep -Fq 'AuthenticAMD' "$log"
        grep -Fq 'HDA controllers=1 (detected only; driver pending)' "$log"
        grep -Eq 'HDA .*reset OK, codec mask=0x[1-9a-f][0-9a-f]*, output streams=[1-9]' "$log"
        if grep -Fq 'final reset timeout' "$log"; then exit 1; fi
    fi
    if grep -Fq 'KERNEL PANIC' "$log"; then cat "$log"; exit 1; fi
done
# Two valid EnoaOS disks with distinct GUIDs must not be ambiguous.
cp --reflink=auto "$image" "$tmp/root.img"
cp --reflink=auto "$image" "$tmp/other.img"
sgdisk -G "$tmp/other.img" >/dev/null
cp "$tmp/other.img" "$tmp/other-before.img"
# Use explicit firmware boot index for root on Q35's first SATA port.
python3 scripts/qemu-scenario.py "$out/distinct-root" --qdrive "if=none,id=chosen,format=raw,file=$tmp/root.img" \
    --device "ide-hd,drive=chosen,bus=ide.0,bootindex=0" --qdrive "if=none,id=other,format=raw,file=$tmp/other.img" \
    --device "ide-hd,drive=other,bus=ide.1" --nic none \
    --ovmf-code "$code" --ovmf-vars "$vars" --boot-wait 25 --end-wait 2 -- ""
grep -Fq 'VFS: GPT boot partition identity available' "$out/distinct-root.serial.txt"
grep -Fq 'VFS: / = sata0p1' "$out/distinct-root.serial.txt"
cmp "$tmp/other-before.img" "$tmp/other.img"
# Two identical system images must never be treated as an unambiguous root.
cp --reflink=auto "$image" "$tmp/duplicate1.img"
cp --reflink=auto "$image" "$tmp/duplicate2.img"
python3 scripts/qemu-scenario.py "$out/ambiguous-root" --disk "$tmp/duplicate1.img" --disk "$tmp/duplicate2.img" \
    --ovmf-code "$code" --ovmf-vars "$vars" --nic none --boot-wait 25 --end-wait 2 -- ""
grep -Fq 'multiple EnoaOS root candidates' "$out/ambiguous-root.serial.txt"
if grep -Fq 'VFS: / = ' "$out/ambiguous-root.serial.txt"; then
    echo "Ambiguous system volumes must not be selected"; exit 1
fi
echo "PASS: two emulated x86 PC profiles, hardware report and ambiguous-root refusal"
audio hda\n{w:2}'
    python3 scripts/qemu-scenario.py "$out/$profile" --ovmf-code "$code" --ovmf-vars "$vars" \
        --boot-wait 25 --end-wait 2 "${args[@]}" -- "$scenario"
    log="$out/$profile.serial.txt"
    grep -Fq '=== ENOA HARDWARE REPORT v1 ===' "$log"
    grep -Fq '=== END ENOA HARDWARE REPORT ===' "$log"
    grep -Eq 'PCI functions=[1-9][0-9]* omitted=0' "$log"
    grep -Eq 'DISK (sata0|nvme0n1) capacity_mib=[1-9][0-9]* logical_sector=512' "$log"
    grep -Fq 'VFS: GPT boot partition identity available' "$log"
    if [[ $profile == intel ]]; then
        grep -Fq 'GenuineIntel' "$log"
        grep -Fq 'HDA controllers=0' "$log"
    else
        grep -Fq 'AuthenticAMD' "$log"
        grep -Fq 'HDA controllers=1 (detected only; driver pending)' "$log"
    fi
    if grep -Fq 'KERNEL PANIC' "$log"; then cat "$log"; exit 1; fi
done
# Two valid EnoaOS disks with distinct GUIDs must not be ambiguous.
cp --reflink=auto "$image" "$tmp/root.img"
cp --reflink=auto "$image" "$tmp/other.img"
sgdisk -G "$tmp/other.img" >/dev/null
cp "$tmp/other.img" "$tmp/other-before.img"
# Use explicit firmware boot index for root on Q35's first SATA port.
python3 scripts/qemu-scenario.py "$out/distinct-root" --qdrive "if=none,id=chosen,format=raw,file=$tmp/root.img" \
    --device "ide-hd,drive=chosen,bus=ide.0,bootindex=0" --qdrive "if=none,id=other,format=raw,file=$tmp/other.img" \
    --device "ide-hd,drive=other,bus=ide.1" --nic none \
    --ovmf-code "$code" --ovmf-vars "$vars" --boot-wait 25 --end-wait 2 -- ""
grep -Fq 'VFS: GPT boot partition identity available' "$out/distinct-root.serial.txt"
grep -Fq 'VFS: / = sata0p1' "$out/distinct-root.serial.txt"
cmp "$tmp/other-before.img" "$tmp/other.img"
# Two identical system images must never be treated as an unambiguous root.
cp --reflink=auto "$image" "$tmp/duplicate1.img"
cp --reflink=auto "$image" "$tmp/duplicate2.img"
python3 scripts/qemu-scenario.py "$out/ambiguous-root" --disk "$tmp/duplicate1.img" --disk "$tmp/duplicate2.img" \
    --ovmf-code "$code" --ovmf-vars "$vars" --nic none --boot-wait 25 --end-wait 2 -- ""
grep -Fq 'multiple EnoaOS root candidates' "$out/ambiguous-root.serial.txt"
if grep -Fq 'VFS: / = ' "$out/ambiguous-root.serial.txt"; then
    echo "Ambiguous system volumes must not be selected"; exit 1
fi
echo "PASS: two emulated x86 PC profiles, hardware report and ambiguous-root refusal"
