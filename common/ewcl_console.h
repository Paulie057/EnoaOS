// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>
#include "pe_imports.h"

namespace ewcl {
constexpr uint64_t STUB_BASE=0xBFEFE000ULL;
constexpr unsigned SLOT=16,RETURN_SLOT=512;
enum Call : uint32_t { ExitProcess=0x1000, GetStdHandle, WriteFile, GetLastError, SetLastError, GetCurrentProcessId, Sleep, CreateFileA, CreateFileW, ReadFile, CloseHandle, GetFileSize, SetFilePointer, GetFileType, VirtualAlloc, VirtualFree };
struct Api {const char* name;Call call;unsigned args;};
inline constexpr Api APIS[]={
    {"ExitProcess",ExitProcess,1},{"GetStdHandle",GetStdHandle,1},
    {"WriteFile",WriteFile,5},{"GetLastError",GetLastError,0},
    {"SetLastError",SetLastError,1},{"GetCurrentProcessId",GetCurrentProcessId,0},
    {"Sleep",Sleep,1},
    {"CreateFileA",CreateFileA,7},{"CreateFileW",CreateFileW,7},
    {"ReadFile",ReadFile,5},{"CloseHandle",CloseHandle,1},{"GetFileSize",GetFileSize,2},
    {"SetFilePointer",SetFilePointer,4},{"GetFileType",GetFileType,1},
    {"VirtualAlloc",VirtualAlloc,4},{"VirtualFree",VirtualFree,3}
};
inline constexpr unsigned API_COUNT=sizeof(APIS)/sizeof(APIS[0]);
static_assert(API_COUNT*SLOT<=RETURN_SLOT);
inline bool equal(const char* a,const char* b,bool fold=false){
    for(;*a&&*b;++a,++b){
        char x=*a,y=*b;
        if(fold){if(x>='A'&&x<='Z')x+=32;if(y>='A'&&y<='Z')y+=32;}
        if(x!=y)return false;
    }
    return *a==*b;
}
inline int resolve(const pe_imports::Symbol& s){
    if(s.by_ordinal||!equal(s.dll,"kernel32.dll",true))return -1;
    for(unsigned i=0;i<API_COUNT;i++)if(equal(s.name,APIS[i].name))return int(i);
    return -1;
}
inline unsigned argc(uint32_t call){
    for(auto api:APIS)if(api.call==call)return api.args;
    return 99;
}
inline void put32(uint8_t* p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=uint8_t(v>>(8*i));}
// User-mode stdcall stubs: MOV EAX, call; INT 80h; RET argument_bytes.
// Kernel never executes bytes from the PE or from this page.
inline void make_stubs(uint8_t* page){
    for(unsigned i=0;i<4096;i++)page[i]=0xcc;
    for(unsigned i=0;i<API_COUNT;i++){
        auto* p=page+i*SLOT;p[0]=0xb8;put32(p+1,APIS[i].call);
        p[5]=0xcd;p[6]=0x80;p[7]=0xc2;p[8]=uint8_t(APIS[i].args*4);p[9]=0;
    }
    // Return from the PE entry point: use EAX as the exit code.
    auto* p=page+RETURN_SLOT;
    p[0]=0x50;p[1]=0x6a;p[2]=0;p[3]=0xb8;put32(p+4,ExitProcess);
    p[8]=0xcd;p[9]=0x80;p[10]=0x0f;p[11]=0x0b;
}
}
