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
 CreateFileA
 CreateFileW
 ReadFile
 CloseHandle
 GetFileSize
 SetFilePointer
 GetFileType
 VirtualAlloc
 VirtualFree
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
cat > "$tmp/files.c" <<'C'
typedef unsigned long DWORD;
typedef unsigned short WCHAR;
typedef void* HANDLE;
#define API __declspec(dllimport)
#define NAME(n) __asm__("_" #n)
API HANDLE __stdcall CreateFileA(const char*,DWORD,DWORD,void*,DWORD,DWORD,HANDLE) NAME(CreateFileA);
API HANDLE __stdcall CreateFileW(const WCHAR*,DWORD,DWORD,void*,DWORD,DWORD,HANDLE) NAME(CreateFileW);
API int __stdcall ReadFile(HANDLE,void*,DWORD,DWORD*,void*) NAME(ReadFile);
API int __stdcall WriteFile(HANDLE,const void*,DWORD,DWORD*,void*) NAME(WriteFile);
API int __stdcall CloseHandle(HANDLE) NAME(CloseHandle);
API DWORD __stdcall GetFileSize(HANDLE,DWORD*) NAME(GetFileSize);
API DWORD __stdcall SetFilePointer(HANDLE,long,long*,DWORD) NAME(SetFilePointer);
API DWORD __stdcall GetFileType(HANDLE) NAME(GetFileType);
API DWORD __stdcall GetLastError(void) NAME(GetLastError);
API HANDLE __stdcall GetStdHandle(DWORD) NAME(GetStdHandle);
#define INVALID ((HANDLE)-1)
#define R 0x80000000ul
#define W 0x40000000ul
static const char file[]="Temp\\ewcl-test.txt";
static const WCHAR wide[]={ 'T','e','m','p','\\','e','w','c','l','-','t','e','s','t','.','t','x','t',0 };
static const WCHAR unsupported[]={0x010d,'.','t','x','t',0};
static const char msg[]="EWCL persisted Windows file\n";
static const char ok[]="EWCL PE32 file operations OK\n";
static char buffer[sizeof msg];
int entry(void){
    DWORD n=0,high=99;
    HANDLE h=CreateFileA(file,R|W,0,0,1,0x80,0);
    if(h==INVALID)return 101;
    if(CreateFileA(file,R,0,0,3,0x80,0)!=INVALID||GetLastError()!=32)return 102;
    if(!WriteFile(h,msg,sizeof msg-1,&n,0)||n!=sizeof msg-1)return 103;
    if(GetFileSize(h,&high)!=sizeof msg-1||high||GetFileType(h)!=1)return 104;
    if(SetFilePointer(h,0,0,0)!=0)return 105;
    if(!ReadFile(h,buffer,sizeof buffer,&n,0)||n!=sizeof msg-1)return 106;
    for(unsigned i=0;i<sizeof msg;i++)if(buffer[i]!=msg[i])return 107;
    if(!ReadFile(h,buffer,1,&n,0)||n)return 108;
    if(!CloseHandle(h))return 109;
    HANDLE next=CreateFileW(wide,R,0,0,3,0x80,0);
    if(next==INVALID||next==h)return 110;
    if(ReadFile(h,buffer,1,&n,0)||GetLastError()!=6)return 111;
    if(WriteFile(next,msg,1,&n,0)||GetLastError()!=5)return 112;
    if(!CloseHandle(next))return 113;
    if(CreateFileA("C:\\system\\ewcl-protected.txt",W,0,0,1,0x80,0)!=INVALID||GetLastError()!=5)return 114;
    if(CreateFileW(unsupported,W,0,0,1,0x80,0)!=INVALID||GetLastError()!=123)return 115;
    if(CreateFileA((const char*)0xc0000000,R,0,0,3,0x80,0)!=INVALID||GetLastError()!=998)return 116;
    if(!WriteFile(GetStdHandle((DWORD)-11),ok,sizeof ok-1,&n,0))return 117;
    return 43;
}
C
cat > "$tmp/memory.c" <<'C'
typedef unsigned long DWORD;
__declspec(dllimport) void* __stdcall VirtualAlloc(void*,DWORD,DWORD,DWORD) __asm__("_VirtualAlloc");
__declspec(dllimport) int __stdcall VirtualFree(void*,DWORD,DWORD) __asm__("_VirtualFree");
__declspec(dllimport) DWORD __stdcall GetLastError(void) __asm__("_GetLastError");
__declspec(dllimport) void* __stdcall GetStdHandle(DWORD) __asm__("_GetStdHandle");
__declspec(dllimport) int __stdcall WriteFile(void*,const void*,DWORD,DWORD*,void*) __asm__("_WriteFile");
static const char ok[]="EWCL PE32 virtual memory OK\n";
int entry(void){
    volatile unsigned char* p=VirtualAlloc(0,4097,0x3000,4);
    if(!p||((DWORD)p&65535))return 121;
    for(unsigned i=0;i<8192;i++)if(p[i])return 122;
    p[0]=23;p[8191]=91;
    void* q=VirtualAlloc(0,1,0x3000,2);
    if(!q||q==(void*)p||*(volatile unsigned char*)q)return 123;
    if(VirtualFree((void*)(p+4096),0,0x8000)||GetLastError()!=487)return 124;
    if(VirtualFree((void*)p,4096,0x8000)||GetLastError()!=87)return 125;
    if(VirtualAlloc(0,4096,0x3000,0x40)||GetLastError()!=87)return 126;
    if(!VirtualFree((void*)p,0,0x8000)||VirtualFree((void*)p,0,0x8000))return 127;
    volatile unsigned char* r=VirtualAlloc(0,4097,0x3000,4);
    if(!r||r[0]||r[8191])return 128;
    if(!VirtualFree((void*)r,0,0x8000)||!VirtualFree(q,0,0x8000))return 129;
    DWORD n=0;
    if(!WriteFile(GetStdHandle((DWORD)-11),ok,sizeof ok-1,&n,0)||n!=sizeof ok-1)return 130;
    return 44;
}
C
for name in hello missing return fault files memory; do
    clang -target i686-pc-windows-msvc -ffreestanding -fno-stack-protector -mno-sse -mno-sse2 -mno-mmx -O2 -c "$tmp/$name.c" -o "$tmp/$name.obj"
    lld-link /entry:entry /subsystem:console /nodefaultlib /fixed /safeseh:no "/out:$tmp/$name.exe" "$tmp/$name.obj" "$tmp/kernel32.lib"
    mcopy -i "$disk@@1M" "$tmp/$name.exe" "::/$name.exe"
done
scenario=$'ci\nheslo1\nheslo1\nwin-pc\n\n{w:3}ci\nheslo1\n{w:4}{!sendkey ctrl-t}{w:1}'
scenario+=$'peimports /hello.exe\n{w:2}run /hello.exe\n{w:1}runwin /missing.exe\n{w:1}runwin /bin/hello\n{w:1}runwin /hello.exe\n{w:2}runwin /return.exe\n{w:1}runwin /fault.exe\n{w:2}runwin /hello.exe\n{w:2}runwin /files.exe\n{w:3}runwin /memory.exe\n{w:3}run32 hello32\n{w:2}hello\n{w:1}native64\n{w:2}'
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
              "Vitej v EnoaOS, native64!","EWCL PE32 file operations OK","[/files.exe skoncil s kodem 43]","EWCL PE32 virtual memory OK","[/memory.exe skoncil s kodem 44]"):
    assert label in log,(label,log)
assert log.count("EWCL PE32: Hello from Windows!")==2,log
assert log.count("[/hello.exe skoncil s kodem 42]")==2,log
print("PASS: real PE32 console and file operations, safe rejection, return and fault isolation")
PY

mtype -i "$disk@@1M" ::/Users/ci/Temp/ewcl-test.txt | grep -Fx 'EWCL persisted Windows file'
if mdir -i "$disk@@1M" ::/system/ewcl-protected.txt >/dev/null 2>&1; then
    echo "Unexpected Windows write to protected system directory"; exit 1
fi
