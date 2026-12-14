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
    scenario+=$'{log:20:=== END ENOA HARDWARE REPORT ===}{w:1}power timer\n{log:20:ACPI PM timer: advanced ticks=}{w:1}audio hda\n'
    if [[ $profile == amd ]]; then
        scenario+=$'{log:45:HDA topology}{w:2}audio hdatest\n{log:60:HDA test: PCM DMA complete, stopped and pages released}'
    else
        scenario+=$'{log:20:HDA: no controller}'
    fi
    log="$out/$profile.serial.txt"
    python3 scripts/qemu-scenario.py "$out/$profile" --ovmf-code "$code" --ovmf-vars "$vars" \
        --boot-wait 25 --end-wait 2 "${args[@]}" -- "$scenario"
    grep -Fq '=== ENOA HARDWARE REPORT v1 ===' "$log"
    grep -Fq '=== END ENOA HARDWARE REPORT ===' "$log"
    grep -Eq 'ACPI platform=[a-z-]+ profile=[0-9]+ hw_reduced=[01] low_power_s0=[01]' "$log"
    grep -Eq 'ACPI fixed power: reset=(io|memory|absent|invalid|unsupported) sleep_control=absent sleep_status=absent pm_timer=io timer_bits=(24|32)' "$log"
    grep -Eq 'ACPI PM timer: advanced ticks=[1-9][0-9]* bits=(24|32) \(read-only\)' "$log"
    grep -Eq 'PCIe MCFG windows=[1-9][0-9]* \(inventory only; ECAM access disabled\)' "$log"
    grep -Eq 'PCI functions=[1-9][0-9]* omitted=0' "$log"
    grep -Fq 'NET inventory: ethernet=1 other=0 modern_pending=0' "$log"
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
        grep -Eq 'HDA route candidate [0-9]+:[0-9]+ <- converter [0-9]+ hops=[1-9][0-9]*' "$log"
        grep -Eq 'HDA route step: nid=[1-9][0-9]* input=[0-9]+ source=[1-9][0-9]*' "$log"
        grep -Eq 'HDA topology [0-9]+:[0-9]+: analog_routes=[1-9][0-9]* complete=1' "$log"
        grep -Fq 'HDA test: PCM DMA complete, stopped and pages released' "$log"
        if grep -Eq 'HDA test: failed|HDA test: DMA stop unconfirmed' "$log"; then cat "$log"; exit 1; fi
        if grep -Eq 'final reset timeout|query stopped|invalid widget range|invalid widget capabilities|invalid pin capabilities|invalid/incomplete connection list|discovery budget exhausted' "$log"; then cat "$log"; exit 1; fi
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
# A genuine 4Kn GPT fixture: primary header at byte 4096, native LBAs.
python3 - "$tmp/native4k.img" <<'PY'
import struct
import sys
import uuid
import zlib
sector = 4096
blocks = 16384
entries = bytearray(128 * 128)
entries[:16] = uuid.UUID("ebd0a0a2-b9e5-4433-87c0-68b6b72699c7").bytes_le
entries[16:32] = uuid.UUID("12345678-9abc-4def-8123-456789abcdef").bytes_le
struct.pack_into("<QQQ", entries, 32, 256, 1023, 0)
entries[128:144] = entries[:16]
entries[144:160] = uuid.UUID("22345678-9abc-4def-8123-456789abcdef").bytes_le
struct.pack_into("<QQQ", entries, 160, 2048, 2815, 0)
disk_guid = uuid.UUID("87654321-abcd-4abc-8123-456789abcdef").bytes_le
def header(current, backup, table):
    h = bytearray(sector)
    struct.pack_into("<8sIIIIQQQQ16sQIII", h, 0, b"EFI PART", 0x10000, 92, 0, 0,
                     current, backup, 6, blocks-6, disk_guid, table, 128, 128, zlib.crc32(entries))
    struct.pack_into("<I", h, 16, zlib.crc32(h[:92]))
    return h
mbr = bytearray(sector)
mbr[450] = 0xee
struct.pack_into("<II", mbr, 454, 1, blocks-1)
mbr[510:512] = b"\x55\xaa"
with open(sys.argv[1], "wb") as f:
    f.truncate(blocks*sector)
    f.write(mbr)
    f.write(header(1, blocks-1, 2))
    f.write(entries)
    f.seek((blocks-5)*sector)
    f.write(entries)
    f.write(header(blocks-1, 1, blocks-5))
    # Small synthetic FAT32 fixture, deliberately like the project's tiny
    # boot volumes rather than a production-size FAT32 disk.
    base = 256 * sector
    b = bytearray(sector)
    b[:3] = b"\xeb\x58\x90"
    b[3:11] = b"ENOAOS  "
    struct.pack_into("<H", b, 11, sector)
    b[13] = 1
    struct.pack_into("<H", b, 14, 32)
    b[16] = 1
    b[21] = 0xf8
    struct.pack_into("<I", b, 32, 768)
    struct.pack_into("<I", b, 36, 1)
    struct.pack_into("<I", b, 44, 2)
    struct.pack_into("<H", b, 48, 1)
    b[64] = 0x80
    b[66] = 0x29
    b[71:82] = b"NATIVE4KN  "
    b[82:90] = b"FAT32   "
    b[510:512] = b"\x55\xaa"
    f.seek(base)
    f.write(b)
    info = bytearray(sector)
    struct.pack_into("<I", info, 0, 0x41615252)
    struct.pack_into("<III", info, 484, 0x61417272, 733, 4)
    struct.pack_into("<I", info, 508, 0xaa550000)
    f.write(info)
    fat = bytearray(sector)
    struct.pack_into("<IIII", fat, 0, 0x0ffffff8, 0x0fffffff, 0x0fffffff, 0x0fffffff)
    f.seek(base + 32*sector)
    f.write(fat)
    data = b"ENO_NATIVE_4KN_FILE_OK\n"
    root = bytearray(sector)
    root[:11] = b"PROBE   TXT"
    root[11] = 0x20
    struct.pack_into("<H", root, 26, 3)
    struct.pack_into("<I", root, 28, len(data))
    f.write(root)
    f.write(data)
    # Independent native-sector exFAT fixture in the second GPT partition.
    # A synthetic boot region, FAT, bitmap and two directory sets: one valid
    # contiguous file and one whose advertised extent exceeds the cluster heap.
    base = 2048 * sector
    volume = 768
    heap = 32
    clusters = volume - heap
    b = bytearray(sector)
    b[:3] = b"\xeb\x76\x90"
    b[3:11] = b"EXFAT   "
    struct.pack_into("<QQIIII", b, 64, 2048, volume, 24, 1, heap, clusters)
    struct.pack_into("<IIHHBBBBB", b, 96, 2, 0x12345678, 0x100, 0, 12, 0, 1, 0x80, 1)
    b[510:512] = b"\x55\xaa"
    # Populate primary and backup boot regions, including checksums.
    region = bytearray(12 * sector)
    region[:sector] = b
    for i in range(1, 9):
        struct.pack_into("<I", region, (i + 1) * sector - 4, 0xaa550000)
    checksum = 0
    for i, value in enumerate(region[:11 * sector]):
        if i not in (106, 107, 112):
            checksum = (((checksum >> 1) | (checksum << 31)) + value) & 0xffffffff
    region[11 * sector:] = struct.pack("<I", checksum) * (sector // 4)
    f.seek(base)
    f.write(region)
    f.write(region)
    fat = bytearray(sector)
    struct.pack_into("<IIIII", fat, 0, 0xfffffff8, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff)
    f.seek(base + 24 * sector)
    f.write(fat)
    root = bytearray(sector)
    root[0] = 0x81
    struct.pack_into("<IQ", root, 20, 3, (clusters + 7) // 8)
    def rotate16(value, byte):
        return (((value >> 1) | (value << 15)) + byte) & 0xffff
    def file_set(name, first, size):
        entry = bytearray(96)
        entry[0:2] = b"\x85\x02"
        struct.pack_into("<H", entry, 4, 0x20)
        entry[32:36] = bytes([0xc0, 3, 0, len(name)])
        name_bytes = name.encode("utf-16le")
        name_hash = 0
        for byte in name_bytes:
            name_hash = rotate16(name_hash, byte)
        struct.pack_into("<H", entry, 36, name_hash)
        struct.pack_into("<Q", entry, 40, size)
        struct.pack_into("<IQ", entry, 52, first, size)
        entry[64] = 0xc1
        entry[66:66 + len(name_bytes)] = name_bytes
        check = 0
        for i, byte in enumerate(entry):
            if i not in (2, 3):
                check = rotate16(check, byte)
        struct.pack_into("<H", entry, 2, check)
        return entry
    data = b"ENO_NATIVE_EXFAT_FILE_OK\n"
    root[32:128] = file_set("PROBE.TXT", 4, len(data))
    root[128:224] = file_set("INVALID.TXT", clusters + 1, 2 * sector)
    f.seek(base + heap * sector)
    f.write(root)
    bitmap = bytearray(sector)
    bitmap[0] = 7
    f.write(bitmap)
    f.write(data)
PY
cp "$tmp/native4k.img" "$tmp/native4k-before.img"
# Use explicit firmware boot index for root on Q35's first SATA port.
python3 scripts/qemu-scenario.py "$out/distinct-root" --qdrive "if=none,id=chosen,format=raw,file=$tmp/root.img" \
    --device "ide-hd,drive=chosen,bus=ide.0,bootindex=0" --qdrive "if=none,id=other,format=raw,file=$tmp/other.img" \
    --device "ide-hd,drive=other,bus=ide.1" --qdrive "if=none,id=overlap,format=raw,file=$tmp/overlap.img" \
    --device "ide-hd,drive=overlap,bus=ide.2" --nic none --nvme4k "$tmp/native4k.img" \
    --ovmf-code "$code" --ovmf-vars "$vars" --boot-wait 25 --end-wait 2 -- \
    $'ci\nheslo1\nheslo1\n4kn-test\n\n{w:4}ci\nheslo1\n{w:5}{!sendkey ctrl-t}{w:1}mountro nvme0n1p1\n{log:20:mountro: nvme0n1p1 (fat32)}cat /media/nvme0n1p1/PROBE.TXT\n{log:20:ENO_NATIVE_4KN_FILE_OK}{w:1}mountro nvme0n1p2\n{log:20:mountro: nvme0n1p2 (exfat)}cat /media/nvme0n1p2/PROBE.TXT\n{log:20:ENO_NATIVE_EXFAT_FILE_OK}{w:1}cat /media/nvme0n1p2/INVALID.TXT\n{log:20:soubor nenalezen: /media/nvme0n1p2/INVALID.TXT}{w:1}mkdir /media/nvme0n1p2/DENIED\n{log:20:jen pro cteni}{w:1}mkdir /media/nvme0n1p1/DENIED\n{log:20:jen pro cteni}{w:1}disktest nvme0n1p1\n{log:20:disktest: odmitnuto (jen testovaci cele disky)}{w:1}disktest nvme0n1\n{log:20:disktest: odmitnuto (disk obsahuje oddily)}'
grep -Fq 'VFS: GPT boot partition identity available' "$out/distinct-root.serial.txt"
grep -Fq 'VFS: / = sata0p1' "$out/distinct-root.serial.txt"
cmp "$tmp/other-before.img" "$tmp/other.img"
grep -Fq "rejected (overlapping partitions)" "$out/distinct-root.serial.txt"
cmp "$tmp/overlap-before.img" "$tmp/overlap.img"
grep -Eq 'GPT: nvme[0-9]+n1 p1 native_lba=256-1023 offset512=2048 count512=6144 read-only' "$out/distinct-root.serial.txt"
grep -Fq 'mountro: nvme0n1p1 (fat32) -> /media/nvme0n1p1 read-only' "$out/distinct-root.serial.txt"
grep -Fq 'ENO_NATIVE_4KN_FILE_OK' "$out/distinct-root.serial.txt"
grep -Eq 'GPT: nvme[0-9]+n1 p2 native_lba=2048-2815 offset512=16384 count512=6144 read-only' "$out/distinct-root.serial.txt"
grep -Fq 'mountro: nvme0n1p2 (exfat) -> /media/nvme0n1p2 read-only' "$out/distinct-root.serial.txt"
grep -Fq 'ENO_NATIVE_EXFAT_FILE_OK' "$out/distinct-root.serial.txt"
grep -Fq 'soubor nenalezen: /media/nvme0n1p2/INVALID.TXT' "$out/distinct-root.serial.txt"
grep -Fq 'mkdir /media/nvme0n1p2/DENIED: jen pro cteni' "$out/distinct-root.serial.txt"
grep -Fq 'mkdir /media/nvme0n1p1/DENIED: jen pro cteni' "$out/distinct-root.serial.txt"
grep -Fq 'disktest: odmitnuto (jen testovaci cele disky)' "$out/distinct-root.serial.txt"
grep -Fq 'disktest: odmitnuto (disk obsahuje oddily)' "$out/distinct-root.serial.txt"
cmp "$tmp/native4k-before.img" "$tmp/native4k.img"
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
