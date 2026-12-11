#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
# Independently linked PE files: map, relocate, free; never run Windows code.
set -Eeuo pipefail
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
disk="$tmp/disk.img"
cp --reflink=auto "$1" "$disk"
out=$4
mkdir -p "$(dirname "$out")"
cat > "$tmp/fixture.c" <<'C'
int value=7;
int *volatile pointer=&value;
int entry(void){return *pointer;}
C
for arch in i686 x86_64; do
    clang -target "$arch-pc-windows-msvc" -ffreestanding -fno-stack-protector -O2 -c "$tmp/fixture.c" -o "$tmp/$arch.obj"
    lld-link /entry:entry /subsystem:console /nodefaultlib /fixed:no "/out:$tmp/$arch.exe" "$tmp/$arch.obj"
    mcopy -i "$disk@@1M" "$tmp/$arch.exe" "::/$arch.exe"
done
printf 'int entry(void){return 7;}\n' > "$tmp/fixed.c"
clang -target x86_64-pc-windows-msvc -ffreestanding -fno-stack-protector -O2 -c "$tmp/fixed.c" -o "$tmp/fixed.obj"
lld-link /entry:entry /subsystem:console /nodefaultlib /fixed "/out:$tmp/fixed.exe" "$tmp/fixed.obj"
mcopy -i "$disk@@1M" "$tmp/fixed.exe" ::/fixed.exe
# Locally authored DLL fixture with a named and an ordinal-only export.
cat > "$tmp/shim.c" <<'C'
int sample_named(void){return 7;}
int sample_ordinal(void){return 11;}
C
cat > "$tmp/shim.def" <<'DEF'
LIBRARY testshim
EXPORTS
 sample_named @1
 sample_ordinal @17 NONAME
DEF
cat > "$tmp/app.c" <<'C'
__declspec(dllimport) int sample_named(void);
__declspec(dllimport) int sample_ordinal(void);
int entry(void){return sample_named()+sample_ordinal();}
C
for arch in i686 x86_64; do
    clang -target "$arch-pc-windows-msvc" -ffreestanding -fno-stack-protector -O2 -c "$tmp/shim.c" -o "$tmp/$arch-shim.obj"
    lld-link /dll /noentry /nodefaultlib "/def:$tmp/shim.def" "/out:$tmp/$arch-testshim.dll" "/implib:$tmp/$arch-testshim.lib" "$tmp/$arch-shim.obj"
    clang -target "$arch-pc-windows-msvc" -ffreestanding -fno-stack-protector -O2 -c "$tmp/app.c" -o "$tmp/$arch-app.obj"
    lld-link /entry:entry /subsystem:console /nodefaultlib "/out:$tmp/$arch-app.exe" "$tmp/$arch-app.obj" "$tmp/$arch-testshim.lib"
    mcopy -i "$disk@@1M" "$tmp/$arch-app.exe" "::/$arch-app.exe"
done
scenario=$'ci\nheslo1\nheslo1\newcl-pc\n\n{w:3}ci\nheslo1\n{w:4}{!sendkey ctrl-t}{w:1}'
scenario+=$'pecheck /i686.exe\n{w:1}pecheck move /i686.exe\n{w:1}pecheck /x86_64.exe\n{w:1}pecheck move /x86_64.exe\n{w:1}pecheck /fixed.exe\n{w:1}pecheck move /fixed.exe\n{w:1}pecheck /bin/hello\n{w:1}peimports /i686-app.exe\n{w:1}peimports /x86_64-app.exe\n{w:1}peimports /fixed.exe\n{w:1}run32 hello32\n{w:2}'
python3 scripts/qemu-scenario.py "$tmp/session" --disk "$disk" \
    --ovmf-code "$2" --ovmf-vars "$3" --nic none --boot-wait 20 --end-wait 3 -- "$scenario"
cp "$tmp/session.serial.txt" "$out.serial.txt"
python3 - "$out.serial.txt" <<'PY'
import re,sys,pathlib
log=pathlib.Path(sys.argv[1]).read_text(errors="replace")
matches=re.findall(r"EWCL map OK: base=0x([0-9a-f]+) entry=0x([0-9a-f]+) pages=(\d+) relocations=(\d+) \(not executed\)",log)
assert len(matches)==5,log
for i in (0,2):
    a,b=matches[i:i+2]
    assert int(b[0],16)-int(a[0],16)==65536,log
    assert int(b[1],16)-int(a[1],16)==65536,log
    assert int(b[2])==int(a[2]) and int(b[3])>0,log
assert "EWCL: nepodporovane nebo poskozene relokace" in log,log
assert "neplatna DOS hlavicka" in log,log
assert "[hello32 skoncil s kodem 32]" in log,log
memory=re.findall(r"EWCL diagnostic PMM before=(\d+) after=(\d+)",log)
assert len(memory)==7,log
assert log.count("Import: testshim.dll!sample_named | IAT RVA ")==2,log
assert log.count("Import: testshim.dll!#17 | IAT RVA ")==2,log
assert log.count("EWCL imports: 2 symbols, 2 shown (inspection only)")==2,log
assert "EWCL imports: 0 symbols, 0 shown (inspection only)" in log,log
print("Mapping diagnostics PMM before/after:",memory)
print("PASS: PE32/PE32+ preferred and shifted mappings, fixed-image refusal, named/ordinal import inventory, cleanup diagnostics, native process still works")
PY
