#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
# Emulated hardware profiles only; never use actual host block devices.
set -Eeuo pipefail
image=$1; code=$2; vars=$3; out=$4
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
# Preserve the failed assertion and guest output in Actions logs as well as artifacts.
report_failure() {
    local rc=$1 line=$2 command=$3
    printf 'Hardware profile failed (exit=%s, line=%s): %s\n' "$rc" "$line" "$command" >&2
    if [[ -n ${log:-} && -f $log ]]; then tail -n 100 "$log" >&2; fi
}
trap 'report_failure "$?" "$LINENO" "$BASH_COMMAND"' ERR
mkdir -p "$out"
qemu-system-x86_64 --version | tee "$out/qemu-version.txt"
for profile in intel amd; do
    cp --reflink=auto "$image" "$tmp/$profile.img"
    args=(--disk "$tmp/$profile.img" --cpu-model Nehalem --smp 2 --mem 1024 --nic e1000)
    if [[ $profile == amd ]]; then
        args=(--nvme "$tmp/$profile.img" --cpu-model Opteron_G3 --smp 4 --mem 2048 --nic e1000e --usb --no-ps2 --hda)
    fi
    scenario=$'ci\nheslo1\nheslo1\nhardware-pc\n\n{w:4}ci\nheslo1\n{w:5}{!sendkey ctrl-t}{w:1}hwreport\n{w:3}'
    scenario+=
    python3 scripts/qemu-scenario.py "$out/$profile" --ovmf-code "$code" --ovmf-vars "$vars" \
        --boot-wait 25 --end-wait 2 "${args[@]}" -- "$scenario"
    log="$out/$profile.serial.txt"
    grep -Fq '=== ENOA HARDWARE REPORT v1 ===' "$log"
    grep -Fq '=== END ENOA HARDWARE REPORT ===' "$log"
    grep -Eq 'ACPI platform=[a-z-]+ profile=[0-9]+ hw_reduced=[01] low_power_s0=[01]' "$log"
    grep -Eq 'PCIe MCFG windows=[1-9][0-9]* \(inventory only; ECAM access disabled\)' "$log"
    grep -Eq 'PCI functions=[1-9][0-9]* omitted=0' "$log"
    # Q35 does not imply that every attached device has a PCIe capability.
    # Intel's legacy e1000/SATA profile reports MSI but no PCIe endpoint.
    grep -Eq 'PCI capabilities: express=[0-9]+ msi=[1-9][0-9]* msix=[0-9]+ pm=[0-9]+ malformed=0' "$log"
    if [[ $profile == amd ]]; then
        # The e1000e/NVMe profile must expose at least one PCIe function.
        grep -Eq 'PCI capabilities: express=[1-9][0-9]* msi=[1-9][0-9]* msix=[0-9]+ pm=[0-9]+ malformed=0' "$log"
        grep -Eq 'PCIe [0-9a-f]{2}:[0-9a-f]{2}\.[0-7] cap_version=[12] type=[0-9]+' "$log"
    fi
    grep -Eq 'DISK (sata0|nvme0n1) capacity_mib=[1-9][0-9]* logical_sector=512' "$log"
    grep -Fq 'VFS: GPT boot partition identity available' "$log"
    if [[ $profile == intel ]]; then
        grep -Fq 'GenuineIntel' "$log"
        grep -Fq 'HDA controllers=0' "$log"
        grep -Fq 'HDA: no controller' "$log"
    else
        grep -Fq 'AuthenticAMD' "$log"
        grep -Eq 'i8042: skipped \((firmware absent|unresponsive)\)' "$log"
        grep -Eq 'controller [0-9]+ queue depth=([2-9]|[1-5][0-9]|6[0-4])' "$log"
        if grep -Fq 'fenced:' "$log"; then cat "$log"; exit 1; fi
        grep -Fq 'HDA controllers=1 (detected only; driver pending)' "$log"
        grep -Eq 'HDA .*reset OK, codec mask=0x[1-9a-f][0-9a-f]*, output streams=[1-9]' "$log"
        grep -Eq 'HDA codec [0-9]+: vendor=[0-9a-f]{4} device=[0-9a-f]{4} revision=[0-9a-f]{8}' "$log"
        grep -Eq 'HDA audio group [0-9]+:[0-9]+: widgets=[1-9][0-9]* output=[1-9][0-9]* input=[0-9]+ pins=[1-9][0-9]*' "$log"
        grep -Eq 'HDA converter [0-9]+:[0-9]+: rates=[0-9a-f]{8} formats=[0-9a-f]{8} analog_pcm48_s16=1' "$log"
        grep -Eq 'HDA pin [0-9]+:[0-9]+: .*output=1 .*analog_candidate=1' "$log"
        grep -Eq 'HDA output inventory [0-9]+:[0-9]+: analog_pins=[1-9][0-9]* pcm48_s16_converters=[1-9][0-9]*' "$log"
        if grep -Eq 'final reset timeout|query stopped|invalid widget range|invalid widget capabilities|invalid pin capabilities|discovery budget exhausted' "$log"; then cat "$log"; exit 1; fi
    fi
    if grep -Fq 'KERNEL PANIC' "$log"; then cat "$log"; exit 1; fi
done
# Two valid EnoaOS disks with distinct GUIDs must not be ambiguous.
cp --reflink=auto "$image" "$tmp/root.img"
cp --reflink=auto "$image" "$tmp/other.img"
sgdisk -G "$tmp/other.img" >/dev/null
cp "$tmp/other.img" "$tmp/other-before.img"
# CRC-consistent overlapping GPT on a separate synthetic data disk.
truncate -s 64M "$tmp/overlap.img"
sgdisk -o -n 1:2048:+8M -t 1:0700 "$tmp/overlap.img" >/dev/null
python3 - "$tmp/overlap.img" <<'PY'
import struct
import sys
import zlib
with open(sys.argv[1], "r+b") as f:
    f.seek(512)
    header = bytearray(f.read(512))
    assert header[:8] == b"EFI PART"
    lba, count, stride = struct.unpack_from("<QII", header, 72)
    assert count >= 2 and stride >= 128
    f.seek(lba * 512)
    table = bytearray(f.read(count * stride))
    assert not any(table[stride:2*stride])
    table[stride:2*stride] = table[:stride]
    table[stride+16] ^= 0x80
    struct.pack_into("<I", header, 88, zlib.crc32(table))
    struct.pack_into("<I", header, 16, 0)
    struct.pack_into("<I", header, 16, zlib.crc32(header[:struct.unpack_from("<I", header, 12)[0]]))
    f.seek(lba * 512)
    f.write(table)
    f.seek(512)
    f.write(header)
PY
cp "$tmp/overlap.img" "$tmp/overlap-before.img"
# Use explicit firmware boot index for root on Q35's first SATA port.
python3 scripts/qemu-scenario.py "$out/distinct-root" --qdrive "if=none,id=chosen,format=raw,file=$tmp/root.img" \
    --device "ide-hd,drive=chosen,bus=ide.0,bootindex=0" --qdrive "if=none,id=other,format=raw,file=$tmp/other.img" \
    --device "ide-hd,drive=other,bus=ide.1" --qdrive "if=none,id=overlap,format=raw,file=$tmp/overlap.img" \
    --device "ide-hd,drive=overlap,bus=ide.2" --nic none \
    --ovmf-code "$code" --ovmf-vars "$vars" --boot-wait 25 --end-wait 2 -- ""
grep -Fq 'VFS: GPT boot partition identity available' "$out/distinct-root.serial.txt"
grep -Fq 'VFS: / = sata0p1' "$out/distinct-root.serial.txt"
cmp "$tmp/other-before.img" "$tmp/other.img"
grep -Fq "rejected (overlapping partitions)" "$out/distinct-root.serial.txt"
cmp "$tmp/overlap-before.img" "$tmp/overlap.img"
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
{log:20:=== END ENOA HARDWARE REPORT ===}audio hda\n{w:4}'
    if [[ $profile == amd ]]; then
        scenario+=
    python3 scripts/qemu-scenario.py "$out/$profile" --ovmf-code "$code" --ovmf-vars "$vars" \
        --boot-wait 25 --end-wait 2 "${args[@]}" -- "$scenario"
    log="$out/$profile.serial.txt"
    grep -Fq '=== ENOA HARDWARE REPORT v1 ===' "$log"
    grep -Fq '=== END ENOA HARDWARE REPORT ===' "$log"
    grep -Eq 'ACPI platform=[a-z-]+ profile=[0-9]+ hw_reduced=[01] low_power_s0=[01]' "$log"
    grep -Eq 'PCIe MCFG windows=[1-9][0-9]* \(inventory only; ECAM access disabled\)' "$log"
    grep -Eq 'PCI functions=[1-9][0-9]* omitted=0' "$log"
    # Q35 does not imply that every attached device has a PCIe capability.
    # Intel's legacy e1000/SATA profile reports MSI but no PCIe endpoint.
    grep -Eq 'PCI capabilities: express=[0-9]+ msi=[1-9][0-9]* msix=[0-9]+ pm=[0-9]+ malformed=0' "$log"
    if [[ $profile == amd ]]; then
        # The e1000e/NVMe profile must expose at least one PCIe function.
        grep -Eq 'PCI capabilities: express=[1-9][0-9]* msi=[1-9][0-9]* msix=[0-9]+ pm=[0-9]+ malformed=0' "$log"
        grep -Eq 'PCIe [0-9a-f]{2}:[0-9a-f]{2}\.[0-7] cap_version=[12] type=[0-9]+' "$log"
    fi
    grep -Eq 'DISK (sata0|nvme0n1) capacity_mib=[1-9][0-9]* logical_sector=512' "$log"
    grep -Fq 'VFS: GPT boot partition identity available' "$log"
    if [[ $profile == intel ]]; then
        grep -Fq 'GenuineIntel' "$log"
        grep -Fq 'HDA controllers=0' "$log"
        grep -Fq 'HDA: no controller' "$log"
    else
        grep -Fq 'AuthenticAMD' "$log"
        grep -Eq 'i8042: skipped \((firmware absent|unresponsive)\)' "$log"
        grep -Eq 'controller [0-9]+ queue depth=([2-9]|[1-5][0-9]|6[0-4])' "$log"
        if grep -Fq 'fenced:' "$log"; then cat "$log"; exit 1; fi
        grep -Fq 'HDA controllers=1 (detected only; driver pending)' "$log"
        grep -Eq 'HDA .*reset OK, codec mask=0x[1-9a-f][0-9a-f]*, output streams=[1-9]' "$log"
        grep -Eq 'HDA codec [0-9]+: vendor=[0-9a-f]{4} device=[0-9a-f]{4} revision=[0-9a-f]{8}' "$log"
        grep -Eq 'HDA audio group [0-9]+:[0-9]+: widgets=[1-9][0-9]* output=[1-9][0-9]* input=[0-9]+ pins=[1-9][0-9]*' "$log"
        grep -Eq 'HDA converter [0-9]+:[0-9]+: rates=[0-9a-f]{8} formats=[0-9a-f]{8} analog_pcm48_s16=1' "$log"
        grep -Eq 'HDA pin [0-9]+:[0-9]+: .*output=1 .*analog_candidate=1' "$log"
        grep -Eq 'HDA output inventory [0-9]+:[0-9]+: analog_pins=[1-9][0-9]* pcm48_s16_converters=[1-9][0-9]*' "$log"
        if grep -Eq 'final reset timeout|query stopped|invalid widget range|invalid widget capabilities|invalid pin capabilities|discovery budget exhausted' "$log"; then cat "$log"; exit 1; fi
    fi
    if grep -Fq 'KERNEL PANIC' "$log"; then cat "$log"; exit 1; fi
done
# Two valid EnoaOS disks with distinct GUIDs must not be ambiguous.
cp --reflink=auto "$image" "$tmp/root.img"
cp --reflink=auto "$image" "$tmp/other.img"
sgdisk -G "$tmp/other.img" >/dev/null
cp "$tmp/other.img" "$tmp/other-before.img"
# CRC-consistent overlapping GPT on a separate synthetic data disk.
truncate -s 64M "$tmp/overlap.img"
sgdisk -o -n 1:2048:+8M -t 1:0700 "$tmp/overlap.img" >/dev/null
python3 - "$tmp/overlap.img" <<'PY'
import struct
import sys
import zlib
with open(sys.argv[1], "r+b") as f:
    f.seek(512)
    header = bytearray(f.read(512))
    assert header[:8] == b"EFI PART"
    lba, count, stride = struct.unpack_from("<QII", header, 72)
    assert count >= 2 and stride >= 128
    f.seek(lba * 512)
    table = bytearray(f.read(count * stride))
    assert not any(table[stride:2*stride])
    table[stride:2*stride] = table[:stride]
    table[stride+16] ^= 0x80
    struct.pack_into("<I", header, 88, zlib.crc32(table))
    struct.pack_into("<I", header, 16, 0)
    struct.pack_into("<I", header, 16, zlib.crc32(header[:struct.unpack_from("<I", header, 12)[0]]))
    f.seek(lba * 512)
    f.write(table)
    f.seek(512)
    f.write(header)
PY
cp "$tmp/overlap.img" "$tmp/overlap-before.img"
# Use explicit firmware boot index for root on Q35's first SATA port.
python3 scripts/qemu-scenario.py "$out/distinct-root" --qdrive "if=none,id=chosen,format=raw,file=$tmp/root.img" \
    --device "ide-hd,drive=chosen,bus=ide.0,bootindex=0" --qdrive "if=none,id=other,format=raw,file=$tmp/other.img" \
    --device "ide-hd,drive=other,bus=ide.1" --qdrive "if=none,id=overlap,format=raw,file=$tmp/overlap.img" \
    --device "ide-hd,drive=overlap,bus=ide.2" --nic none \
    --ovmf-code "$code" --ovmf-vars "$vars" --boot-wait 25 --end-wait 2 -- ""
grep -Fq 'VFS: GPT boot partition identity available' "$out/distinct-root.serial.txt"
grep -Fq 'VFS: / = sata0p1' "$out/distinct-root.serial.txt"
cmp "$tmp/other-before.img" "$tmp/other.img"
grep -Fq "rejected (overlapping partitions)" "$out/distinct-root.serial.txt"
cmp "$tmp/overlap-before.img" "$tmp/overlap.img"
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
{log:30:HDA output inventory}'
    fi
    python3 scripts/qemu-scenario.py "$out/$profile" --ovmf-code "$code" --ovmf-vars "$vars" \
        --boot-wait 25 --end-wait 2 "${args[@]}" -- "$scenario"
    log="$out/$profile.serial.txt"
    grep -Fq '=== ENOA HARDWARE REPORT v1 ===' "$log"
    grep -Fq '=== END ENOA HARDWARE REPORT ===' "$log"
    grep -Eq 'ACPI platform=[a-z-]+ profile=[0-9]+ hw_reduced=[01] low_power_s0=[01]' "$log"
    grep -Eq 'PCIe MCFG windows=[1-9][0-9]* \(inventory only; ECAM access disabled\)' "$log"
    grep -Eq 'PCI functions=[1-9][0-9]* omitted=0' "$log"
    # Q35 does not imply that every attached device has a PCIe capability.
    # Intel's legacy e1000/SATA profile reports MSI but no PCIe endpoint.
    grep -Eq 'PCI capabilities: express=[0-9]+ msi=[1-9][0-9]* msix=[0-9]+ pm=[0-9]+ malformed=0' "$log"
    if [[ $profile == amd ]]; then
        # The e1000e/NVMe profile must expose at least one PCIe function.
        grep -Eq 'PCI capabilities: express=[1-9][0-9]* msi=[1-9][0-9]* msix=[0-9]+ pm=[0-9]+ malformed=0' "$log"
        grep -Eq 'PCIe [0-9a-f]{2}:[0-9a-f]{2}\.[0-7] cap_version=[12] type=[0-9]+' "$log"
    fi
    grep -Eq 'DISK (sata0|nvme0n1) capacity_mib=[1-9][0-9]* logical_sector=512' "$log"
    grep -Fq 'VFS: GPT boot partition identity available' "$log"
    if [[ $profile == intel ]]; then
        grep -Fq 'GenuineIntel' "$log"
        grep -Fq 'HDA controllers=0' "$log"
        grep -Fq 'HDA: no controller' "$log"
    else
        grep -Fq 'AuthenticAMD' "$log"
        grep -Eq 'i8042: skipped \((firmware absent|unresponsive)\)' "$log"
        grep -Eq 'controller [0-9]+ queue depth=([2-9]|[1-5][0-9]|6[0-4])' "$log"
        if grep -Fq 'fenced:' "$log"; then cat "$log"; exit 1; fi
        grep -Fq 'HDA controllers=1 (detected only; driver pending)' "$log"
        grep -Eq 'HDA .*reset OK, codec mask=0x[1-9a-f][0-9a-f]*, output streams=[1-9]' "$log"
        grep -Eq 'HDA codec [0-9]+: vendor=[0-9a-f]{4} device=[0-9a-f]{4} revision=[0-9a-f]{8}' "$log"
        grep -Eq 'HDA audio group [0-9]+:[0-9]+: widgets=[1-9][0-9]* output=[1-9][0-9]* input=[0-9]+ pins=[1-9][0-9]*' "$log"
        grep -Eq 'HDA converter [0-9]+:[0-9]+: rates=[0-9a-f]{8} formats=[0-9a-f]{8} analog_pcm48_s16=1' "$log"
        grep -Eq 'HDA pin [0-9]+:[0-9]+: .*output=1 .*analog_candidate=1' "$log"
        grep -Eq 'HDA output inventory [0-9]+:[0-9]+: analog_pins=[1-9][0-9]* pcm48_s16_converters=[1-9][0-9]*' "$log"
        if grep -Eq 'final reset timeout|query stopped|invalid widget range|invalid widget capabilities|invalid pin capabilities|discovery budget exhausted' "$log"; then cat "$log"; exit 1; fi
    fi
    if grep -Fq 'KERNEL PANIC' "$log"; then cat "$log"; exit 1; fi
done
# Two valid EnoaOS disks with distinct GUIDs must not be ambiguous.
cp --reflink=auto "$image" "$tmp/root.img"
cp --reflink=auto "$image" "$tmp/other.img"
sgdisk -G "$tmp/other.img" >/dev/null
cp "$tmp/other.img" "$tmp/other-before.img"
# CRC-consistent overlapping GPT on a separate synthetic data disk.
truncate -s 64M "$tmp/overlap.img"
sgdisk -o -n 1:2048:+8M -t 1:0700 "$tmp/overlap.img" >/dev/null
python3 - "$tmp/overlap.img" <<'PY'
import struct
import sys
import zlib
with open(sys.argv[1], "r+b") as f:
    f.seek(512)
    header = bytearray(f.read(512))
    assert header[:8] == b"EFI PART"
    lba, count, stride = struct.unpack_from("<QII", header, 72)
    assert count >= 2 and stride >= 128
    f.seek(lba * 512)
    table = bytearray(f.read(count * stride))
    assert not any(table[stride:2*stride])
    table[stride:2*stride] = table[:stride]
    table[stride+16] ^= 0x80
    struct.pack_into("<I", header, 88, zlib.crc32(table))
    struct.pack_into("<I", header, 16, 0)
    struct.pack_into("<I", header, 16, zlib.crc32(header[:struct.unpack_from("<I", header, 12)[0]]))
    f.seek(lba * 512)
    f.write(table)
    f.seek(512)
    f.write(header)
PY
cp "$tmp/overlap.img" "$tmp/overlap-before.img"
# Use explicit firmware boot index for root on Q35's first SATA port.
python3 scripts/qemu-scenario.py "$out/distinct-root" --qdrive "if=none,id=chosen,format=raw,file=$tmp/root.img" \
    --device "ide-hd,drive=chosen,bus=ide.0,bootindex=0" --qdrive "if=none,id=other,format=raw,file=$tmp/other.img" \
    --device "ide-hd,drive=other,bus=ide.1" --qdrive "if=none,id=overlap,format=raw,file=$tmp/overlap.img" \
    --device "ide-hd,drive=overlap,bus=ide.2" --nic none \
    --ovmf-code "$code" --ovmf-vars "$vars" --boot-wait 25 --end-wait 2 -- ""
grep -Fq 'VFS: GPT boot partition identity available' "$out/distinct-root.serial.txt"
grep -Fq 'VFS: / = sata0p1' "$out/distinct-root.serial.txt"
cmp "$tmp/other-before.img" "$tmp/other.img"
grep -Fq "rejected (overlapping partitions)" "$out/distinct-root.serial.txt"
cmp "$tmp/overlap-before.img" "$tmp/overlap.img"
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
