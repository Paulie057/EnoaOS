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
    scenario+=$'{log:20:=== END ENOA HARDWARE REPORT ===}audio hda\n'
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
# Separate exFAT partition and deliberately invalid exFAT volume.
for index, first, last in ((1, 2048, 3071), (2, 4096, 4351)):
    off = index * 128
    entries[off:off+16] = entries[:16]
    entries[off+16:off+32] = uuid.UUID(int=0x123456789abc4def8123456789abcdef + index).bytes_le
    struct.pack_into("<QQQ", entries, off+32, first, last, 0)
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

    # Synthetic exFAT with 4096-byte filesystem sectors and two files:
    # one contiguous and one allocated through the FAT. The complete boot
    # regions include checksums, although the current driver does not check them.
    def rotate_add(data, bits, skip=()):
        value = 0
        for i, byte in enumerate(data):
            if i not in skip:
                value = (((value >> 1) | ((value & 1) << (bits-1))) + byte) & ((1 << bits)-1)
        return value

    def boot_region(first, length):
        region = bytearray(12 * sector)
        region[:3] = b"\xeb\x76\x90"
        region[3:11] = b"EXFAT   "
        struct.pack_into("<QQIIIIIIHH", region, 64, first, length,
                         24, 1, 25, 999, 2, 0x454e4f41, 0x0100, 0)
        # Revision/flags occupy bytes 104..107; geometry begins at 108.
        region[108:113] = bytes((12, 0, 1, 0x80, 0))
        region[510:512] = b"\x55\xaa"
        for i in range(1, 9):
            struct.pack_into("<I", region, (i+1)*sector-4, 0xaa550000)
        checksum = rotate_add(region[:11*sector], 32, (106, 107, 112))
        region[11*sector:] = struct.pack("<I", checksum) * (sector//4)
        return region

    base = 2048 * sector
    region = boot_region(2048, 1024)
    f.seek(base)
    f.write(region)
    f.write(region)
    fat = bytearray(sector)
    # Clusters 2=root, 3=bitmap, 4=upcase, 5=contiguous, 6->8=FAT file.
    # Cluster 7 is deliberately not allocated: a sequential read is wrong.
    struct.pack_into("<9I", fat, 0, 0xfffffff8, 0xffffffff,
                     0xffffffff, 0xffffffff, 0xffffffff, 0, 8, 0, 0xffffffff)
    f.write(fat)
    # A compact ASCII-folding upcase table with identity runs for all other
    # code points. This is a synthetic fixture, not a formatter.
    upcase = struct.pack("<HH", 0xffff, 97)
    upcase += struct.pack("<26H", *range(65, 91))
    upcase += struct.pack("<HH", 0xffff, 65536-123)
    root = bytearray(sector)
    root[0] = 0x81
    struct.pack_into("<IQ", root, 20, 3, (999+7)//8)
    root[32] = 0x82
    struct.pack_into("<I", root, 36, rotate_add(upcase, 32))
    struct.pack_into("<IQ", root, 52, 4, len(upcase))
    def file_set(name, data, cluster, flags):
        name_bytes = name.encode("utf-16le")
        result = bytearray(96)
        result[0:2] = bytes((0x85, 2))
        struct.pack_into("<H", result, 4, 0x20)
        result[32:36] = bytes((0xc0, flags, 0, len(name)))
        struct.pack_into("<H", result, 36, rotate_add(name.upper().encode("utf-16le"), 16))
        struct.pack_into("<Q", result, 40, len(data))
        struct.pack_into("<IQ", result, 52, cluster, len(data))
        result[64] = 0xc1
        result[66:66+len(name_bytes)] = name_bytes
        struct.pack_into("<H", result, 2, rotate_add(result, 16, (2, 3)))
        return result
    contiguous = b"ENO_EXFAT_4KN_CONTIG_OK\n"
    chained = (b"A"*63 + b"\n") * 64 + b"ENO_EXFAT_4KN_FAT_OK\n"
    root[64:160] = file_set("CONTIG.TXT", contiguous, 5, 3)
    root[160:256] = file_set("CHAIN.TXT", chained, 6, 1)
    f.write(root)
    f.write(bytes((0x5f,)) + bytes(sector-1))
    f.write(upcase.ljust(sector, b"\0"))
    f.write(contiguous.ljust(sector, b"\0"))
    f.write(chained[:sector])
    f.write(b"!" * sector)  # unallocated cluster 7
    f.write(chained[sector:].ljust(sector, b"\0"))
    # CRC-valid GPT, recognizable exFAT signature, impossible volume length:
    # 1024 sectors declared in a 256-sector partition.
    f.seek(4096 * sector)
    invalid = boot_region(4096, 1024)
    f.write(invalid)
    f.write(invalid)
PY
cp "$tmp/native4k.img" "$tmp/native4k-before.img"
# Use explicit firmware boot index for root on Q35's first SATA port.
python3 scripts/qemu-scenario.py "$out/distinct-root" --qdrive "if=none,id=chosen,format=raw,file=$tmp/root.img" \
    --device "ide-hd,drive=chosen,bus=ide.0,bootindex=0" --qdrive "if=none,id=other,format=raw,file=$tmp/other.img" \
    --device "ide-hd,drive=other,bus=ide.1" --qdrive "if=none,id=overlap,format=raw,file=$tmp/overlap.img" \
    --device "ide-hd,drive=overlap,bus=ide.2" --nic none --nvme4k "$tmp/native4k.img" \
    --ovmf-code "$code" --ovmf-vars "$vars" --boot-wait 25 --end-wait 2 -- \
    $'ci\nheslo1\nheslo1\n4kn-test\n\n{w:4}ci\nheslo1\n{w:5}{!sendkey ctrl-t}{w:1}mountro nvme0n1p1\n{log:20:mountro: nvme0n1p1 (fat32)}cat /media/nvme0n1p1/PROBE.TXT\n{log:20:ENO_NATIVE_4KN_FILE_OK}mkdir /media/nvme0n1p1/DENIED\n{log:20:jen pro cteni}{w:1}disktest nvme0n1p1\n{log:20:disktest: odmitnuto (jen testovaci cele disky)}{w:1}disktest nvme0n1\n{log:20:disktest: odmitnuto (disk obsahuje oddily)}mountro nvme0n1p2\n{log:20:mountro: nvme0n1p2 (exfat)}cat /media/nvme0n1p2/contig.txt\n{log:20:ENO_EXFAT_4KN_CONTIG_OK}cat /media/nvme0n1p2/CHAIN.TXT\n{log:20:ENO_EXFAT_4KN_FAT_OK}mkdir /media/nvme0n1p2/DENIED\n{log:20:jen pro cteni}mountro nvme0n1p3\n{log:20:mountro: nepodporovany souborovy system}'
grep -Fq 'VFS: GPT boot partition identity available' "$out/distinct-root.serial.txt"
grep -Fq 'VFS: / = sata0p1' "$out/distinct-root.serial.txt"
cmp "$tmp/other-before.img" "$tmp/other.img"
grep -Fq "rejected (overlapping partitions)" "$out/distinct-root.serial.txt"
cmp "$tmp/overlap-before.img" "$tmp/overlap.img"
grep -Eq 'GPT: nvme[0-9]+n1 p1 native_lba=256-1023 offset512=2048 count512=6144 read-only' "$out/distinct-root.serial.txt"
grep -Fq 'mountro: nvme0n1p1 (fat32) -> /media/nvme0n1p1 read-only' "$out/distinct-root.serial.txt"
grep -Fq 'ENO_NATIVE_4KN_FILE_OK' "$out/distinct-root.serial.txt"
grep -Fq 'mkdir /media/nvme0n1p1/DENIED: jen pro cteni' "$out/distinct-root.serial.txt"
grep -Fq 'disktest: odmitnuto (jen testovaci cele disky)' "$out/distinct-root.serial.txt"
grep -Fq 'disktest: odmitnuto (disk obsahuje oddily)' "$out/distinct-root.serial.txt"
grep -Fq 'mountro: nvme0n1p2 (exfat) -> /media/nvme0n1p2 read-only' "$out/distinct-root.serial.txt"
grep -Fq 'ENO_EXFAT_4KN_CONTIG_OK' "$out/distinct-root.serial.txt"
grep -Fq 'ENO_EXFAT_4KN_FAT_OK' "$out/distinct-root.serial.txt"
if grep -Fq '!!!!!!!!!!!!!!!!' "$out/distinct-root.serial.txt"; then
    echo 'exFAT read crossed into unallocated cluster 7'; exit 1
fi
grep -Fq 'mkdir /media/nvme0n1p2/DENIED: jen pro cteni' "$out/distinct-root.serial.txt"
grep -Fq 'mountro: nepodporovany souborovy system' "$out/distinct-root.serial.txt"
if grep -Eq 'mountro: nvme0n1p3 \(|KERNEL PANIC' "$out/distinct-root.serial.txt"; then
    cat "$out/distinct-root.serial.txt"; exit 1
fi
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
