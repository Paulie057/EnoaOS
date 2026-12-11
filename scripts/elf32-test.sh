#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
# Run experimental native ELF32 alongside existing ELF64 on a disposable disk.
set -Eeuo pipefail
trap 'rc=$?; echo "ELF32 regression failed at line $LINENO: $BASH_COMMAND ($rc)"; if test -n "${log:-}" && test -f "$log"; then tail -c 16000 "$log"; fi; exit "$rc"' ERR
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cp --reflink=auto "$1" "$tmp/disk.img"
out=$4
mkdir -p "$(dirname "$out")"
# Build real independent PE fixtures; no Windows DLLs or SDK required.
printf 'int entry(void) { return 7; }\n' > "$tmp/pe.c"
for arch in i686 x86_64; do
    clang -target "$arch-pc-windows-msvc" -ffreestanding -fno-stack-protector -O2 -c "$tmp/pe.c" -o "$tmp/$arch.obj"
    lld-link /entry:entry /subsystem:console /nodefaultlib /fixed "/out:$tmp/$arch.exe" "$tmp/$arch.obj"
    mcopy -i "$tmp/disk.img@@1M" "$tmp/$arch.exe" "::/$arch.exe"
done
scenario=$'ci\nheslo1\nheslo1\nelf-pc\n\n{w:3}ci\nheslo1\n{w:4}{!sendkey ctrl-t}{w:1}'
scenario+=$'hello32\n{w:1}run32 hello\n{w:1}run32 hello32\n{w:2}run32 hello32 fault\n{w:2}run32 hello32 syscall\n{w:2}run32 hello32\n{w:2}run32 demo32 ok\n{w:2}appinstall x86demo /bin/demo32\n{w:1}appinstall x86demo /bin/hello\n{w:1}run32 x86demo ok\n{w:2}run32 "/Program Files (x86)/x86demo/x86demo" ok\n{w:2}run "/Program Files (x86)/x86demo/x86demo"\n{w:1}apps\n{w:1}exeinfo /bin/demo32\n{w:1}exeinfo /i686.exe\n{w:1}exeinfo /x86_64.exe\n{w:1}appinstall winfixture /i686.exe\n{w:1}run /i686.exe\n{w:1}hello\n{w:1}native64\n{w:2}'
python3 scripts/qemu-scenario.py "$tmp/session" --disk "$tmp/disk.img" \
    --ovmf-code "$2" --ovmf-vars "$3" --nic none --boot-wait 20 --end-wait 2 -- "$scenario"
cp "$tmp/session.serial.txt" "$out.serial.txt"
log="$out.serial.txt"
for label in 'ELF32: pouzij experimentalni run32' 'run32 vyzaduje ELF32' \
    'ELF32: Hello from native i386 ring 3!' '[hello32 skoncil s kodem -134]' \
    'ELF32 C: arguments, heap and file I/O OK' '[demo32 skoncil s kodem 33]' \
    'appinstall: /Program Files (x86)/x86demo/x86demo' 'appinstall x86demo: uz existuje' '[x86demo skoncil s kodem 33]' \
    'ELF32 | i386' 'Windows PE32 | i386' 'Windows PE32+ | x86-64' \
    'appinstall winfixture: neplatny argument' 'Pouze inspekce, Windows runtime zatim neni podporovan.' \
    'Vitej v EnoaOS, native64!' '[hello skoncil s kodem 0]'; do
    grep -Fq "$label" "$log" || { cat "$log"; exit 1; }
done
test "$(grep -Fc '[hello32 skoncil s kodem 32]' "$log")" -eq 2
test "$(grep -Fc '[x86demo skoncil s kodem 33]' "$log")" -eq 1
test "$(grep -Fc '[/Program Files (x86)/x86demo/x86demo skoncil s kodem 33]' "$log")" -eq 1
test "$(grep -Fc 'ELF32: pouzij experimentalni run32' "$log")" -eq 2
mcopy -i "$tmp/disk.img@@1M" "::/Program Files (x86)/x86demo/x86demo" "$tmp/installed32"
mcopy -i "$tmp/disk.img@@1M" ::/bin/demo32 "$tmp/original32"
cmp "$tmp/installed32" "$tmp/original32"
if mdir -i "$tmp/disk.img@@1M" "::/Program Files/x86demo" >/dev/null 2>&1; then
    echo "ELF32 routed to wrong directory"; exit 1
fi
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
for root in 'Program Files' 'Program Files (x86)'; do
    if mdir -i "$tmp/disk.img@@1M" "::/$root/winfixture" >/dev/null 2>&1; then
        echo "PE incorrectly installed as native ELF"; exit 1
    fi
done
echo "PASS: native i386 C runtime and file I/O, x86 packages, real PE32/PE32+ inspection, native64 coexistence"
