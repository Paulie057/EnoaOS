#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
# Run experimental native ELF32 alongside existing ELF64 on a disposable disk.
set -euo pipefail
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cp --reflink=auto "$1" "$tmp/disk.img"
out=$4
mkdir -p "$(dirname "$out")"
scenario=$'ci\nheslo1\nheslo1\nelf-pc\n\n{w:3}ci\nheslo1\n{w:4}{!sendkey ctrl-t}{w:1}'
scenario+=$'hello32\n{w:1}run32 hello\n{w:1}run32 hello32\n{w:2}run32 hello32 fault\n{w:2}run32 hello32 syscall\n{w:2}run32 hello32\n{w:2}run32 demo32 ok\n{w:2}hello\n{w:1}native64\n{w:2}'
python3 scripts/qemu-scenario.py "$tmp/session" --disk "$tmp/disk.img" \
    --ovmf-code "$2" --ovmf-vars "$3" --nic none --boot-wait 20 --end-wait 2 -- "$scenario"
cp "$tmp/session.serial.txt" "$out.serial.txt"
log="$out.serial.txt"
for label in 'ELF32: pouzij experimentalni run32' 'run32 vyzaduje ELF32' \
    'ELF32: Hello from native i386 ring 3!' '[hello32 skoncil s kodem -134]' \
    'ELF32 C: arguments, heap and file I/O OK' '[demo32 skoncil s kodem 33]' \
    'Vitej v EnoaOS, native64!' '[hello skoncil s kodem 0]'; do
    grep -Fq "$label" "$log" || { cat "$log"; exit 1; }
done
test "$(grep -Fc '[hello32 skoncil s kodem 32]' "$log")" -eq 2
test "$(grep -Ec '\[hello32 skoncil s kodem (-38|-134)\]' "$log")" -eq 2
mtype -i "$tmp/disk.img@@1M" ::/bin/hello32 > "$tmp/hello32"
python3 - "$tmp/hello32" <<'PY'
import pathlib, sys
p = pathlib.Path(sys.argv[1]).read_bytes()
assert p[:7] == b'\x7fELF\x01\x01\x01' and p[18:20] == b'\x03\x00'
PY
mtype -i "$tmp/disk.img@@1M" ::/Users/ci/Temp/enoa32-test.txt | grep -Fx 'Native Enoa32 file I/O'
if mdir -i "$tmp/disk.img@@1M" ::/system/enoa32-protected.txt >/dev/null 2>&1; then
    echo "Unexpected write into protected system directory"; exit 1
fi
echo "PASS: experimental native i386 ABI, C runtime, persisted file I/O, protected paths and ELF64 coexistence"
