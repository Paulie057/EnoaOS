#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
# Compile our own PE test programs with a metadata-only import library.
# No Windows DLL files, external executables or host execution.
set -Eeuo pipefail
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
disk="$tmp/disk.img"
cp --reflink=auto "$1" "$disk"
out=$4
mkdir -p "$(dirname "$out")"
cat > "$tmp/kernel32.def" <<'DEF'
LIBRARY KERNEL32.dll
EXPORTS
 ExitProcess
 GetStdHandle
 WriteFile
 GetLastError
 SetLastError
 GetCurrentProcessId
 Sleep
 GetTickCount
DEF
lld-link /lib "/def:$tmp/kernel32.def" /machine:x86 "/out:$tmp/kernel32.lib"
cat > "$tmp/hello.c" <<'C'
typedef unsigned long DWORD;
__declspec(dllimport) void __stdcall ExitProcess(DWORD) __asm__("_ExitProcess");
__declspec(dllimport) void* __stdcall GetStdHandle(DWORD) __asm__("_GetStdHandle");
__declspec(dllimport) int __stdcall WriteFile(void*,const void*,DWORD,DWORD*,void*) __asm__("_WriteFile");
__declspec(dllimport) DWORD __stdcall GetLastError(void) __asm__("_GetLastError");
__declspec(dllimport) void __stdcall SetLastError(DWORD) __asm__("_SetLastError");
__declspec(dllimport) DWORD __stdcall GetCurrentProcessId(void) __asm__("_GetCurrentProcessId");
__declspec(dllimport) void __stdcall Sleep(DWORD) __asm__("_Sleep");
static const char s[]="EWCL PE32: Hello from Windows!\n";
int entry(void){
    DWORD n=0;void* out=GetStdHandle((DWORD)-11);
    if(!GetCurrentProcessId())return 91;
    SetLastError(123);if(GetLastError()!=123)return 92;
    if(WriteFile((void*)99,s,sizeof(s)-1,&n,0)||n||GetLastError()!=6)return 93;
    if(WriteFile(out,(void*)0xc0000000,4,&n,0)||n||GetLastError()!=998)return 94;
    if(WriteFile(out,s,sizeof(s)-1,(DWORD*)0xc0000000,0)||GetLastError()!=998)return 97;
    if(!WriteFile(out,s,sizeof(s)-1,&n,0)||n!=sizeof(s)-1)return 95;
    Sleep(10);ExitProcess(42);return 96;
}
C
cat > "$tmp/missing.c" <<'C'
__declspec(dllimport) unsigned long __stdcall GetTickCount(void) __asm__("_GetTickCount");
int entry(void){return GetTickCount();}
C
printf 'int entry(void){return 17;}\n' > "$tmp/return.c"
printf 'int entry(void){__asm__ volatile("ud2");return 0;}\n' > "$tmp/fault.c"
for name in hello missing return fault; do
    clang -target i686-pc-windows-msvc -ffreestanding -fno-stack-protector -mno-sse -mno-sse2 -mno-mmx -O2 -c "$tmp/$name.c" -o "$tmp/$name.obj"
    lld-link /entry:entry /subsystem:console /nodefaultlib /fixed /safeseh:no "/out:$tmp/$name.exe" "$tmp/$name.obj" "$tmp/kernel32.lib"
    mcopy -i "$disk@@1M" "$tmp/$name.exe" "::/$name.exe"
done
scenario=$'ci\nheslo1\nheslo1\nwin-pc\n\n{w:3}ci\nheslo1\n{w:4}{!sendkey ctrl-t}{w:1}'
scenario+=$'peimports /hello.exe\n{w:2}run /hello.exe\n{w:1}runwin /missing.exe\n{w:1}runwin /bin/hello\n{w:1}runwin /hello.exe\n{w:2}runwin /return.exe\n{w:1}runwin /fault.exe\n{w:2}runwin /hello.exe\n{w:2}run32 hello32\n{w:2}hello\n{w:1}native64\n{w:2}'
python3 scripts/qemu-scenario.py "$tmp/session" --disk "$disk" \
    --ovmf-code "$2" --ovmf-vars "$3" --nic none --boot-wait 20 --end-wait 3 -- "$scenario"
cp "$tmp/session.serial.txt" "$out.serial.txt"
python3 - "$out.serial.txt" <<'PY'
import pathlib,sys
log=pathlib.Path(sys.argv[1]).read_text(errors="replace")
for label in ("EWCL imports: 7 symbols, 7 shown (inspection only)",
              "neplatna ELF signatura","EWCL: nepodporovany import nebo IAT",
              "neplatna DOS hlavicka","[/return.exe skoncil s kodem 17]",
              "[/fault.exe skoncil s kodem -134]","[hello32 skoncil s kodem 32]",
              "Vitej v EnoaOS, native64!"):
    assert label in log,(label,log)
assert log.count("EWCL PE32: Hello from Windows!")==2,log
assert log.count("[/hello.exe skoncil s kodem 42]")==2,log
print("PASS: real PE32 console process, seven KERNEL32 calls, safe rejection, return and fault isolation")
PY
