// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

// No casting untrusted bytes to aligned C++ structs. Shared by the native
// loader and future i386 compatibility mode. Validation does not map memory.
namespace elf_image {
enum class Abi { Unknown, X86_64, I386 };
struct Segment {
    uint32_t type,flags;
    uint64_t offset,vaddr,filesz,memsz,align;
};
struct Image {
    Abi abi=Abi::Unknown;
    uint64_t entry=0,phoff=0;
    uint16_t phsize=0,phnum=0;
};
constexpr uint64_t MIN=0x10000, TOP64=0x0000800000000000ULL, TOP32=0xC0000000ULL;
constexpr bool span(uint64_t off,uint64_t n,uint64_t size){return off<=size&&n<=size-off;}
inline uint64_t le(const uint8_t* p,unsigned n){
    uint64_t v=0;for(unsigned i=0;i<n;i++)v|=uint64_t(p[i])<<(8*i);return v;
}
inline Segment segment(const uint8_t* data,const Image& img,unsigned i){
    const auto* p=data+img.phoff+uint64_t(i)*img.phsize;
    Segment s{};
    s.type=le(p,4);
    if(img.abi==Abi::X86_64){
        s.flags=le(p+4,4);s.offset=le(p+8,8);s.vaddr=le(p+16,8);
        s.filesz=le(p+32,8);s.memsz=le(p+40,8);s.align=le(p+48,8);
    }else{
        s.offset=le(p+4,4);s.vaddr=le(p+8,4);
        s.filesz=le(p+16,4);s.memsz=le(p+20,4);s.flags=le(p+24,4);s.align=le(p+28,4);
    }
    return s;
}
inline bool validate(const uint8_t* data,uint64_t size,Image& out,const char** error=nullptr){
    out={};Image img{};
    auto fail=[&](const char* reason){if(error)*error=reason;return false;};
    if(error)*error=nullptr;
    if(!data||size<16||data[0]!=0x7f||data[1]!='E'||data[2]!='L'||data[3]!='F')
        return fail("neplatna ELF signatura");
    if(data[5]!=1||data[6]!=1)return fail("nepodporovany ELF format");
    bool wide=data[4]==2;
    if(!wide&&data[4]!=1)return fail("neplatna ELF trida");
    unsigned header=wide?64:52,phsize=wide?56:32;
    if(size<header)return fail("neuplna ELF hlavicka");
    if(le(data+16,2)!=2||le(data+20,4)!=1)return fail("neni staticky ELF ET_EXEC");
    if(le(data+18,2)!=(wide?62:3))return fail("nepodporovana ELF architektura");
    img.abi=wide?Abi::X86_64:Abi::I386;
    img.entry=le(data+24,wide?8:4);
    img.phoff=le(data+(wide?32:28),wide?8:4);
    if(le(data+(wide?52:40),2)!=header)return fail("neplatna velikost ELF hlavicky");
    img.phsize=le(data+(wide?54:42),2);
    img.phnum=le(data+(wide?56:44),2);
    if(img.phsize!=phsize||!img.phnum||img.phnum>1024||img.phoff<header||
       !span(img.phoff,uint64_t(img.phsize)*img.phnum,size))
        return fail("poskozene program headers");
    uint64_t top=wide?TOP64:TOP32;
    bool entry=false,loaded=false;
    for(unsigned i=0;i<img.phnum;i++){
        auto s=segment(data,img,i);
        if(s.type==3)return fail("dynamicky interpreter neni podporovan");
        if(s.type!=1)continue;
        if(s.filesz>s.memsz||!span(s.offset,s.filesz,size))return fail("poskozeny segment");
        if(!s.memsz)continue;
        if(s.vaddr<MIN||s.vaddr>=top||s.memsz>top-s.vaddr)return fail("segment mimo uzivatelsky prostor");
        if(s.align>1&&((s.align&(s.align-1))||(s.offset%s.align!=s.vaddr%s.align)))
            return fail("neplatne zarovnani segmentu");
        loaded=true;
        if((s.flags&1)&&img.entry>=s.vaddr&&img.entry-s.vaddr<s.memsz)entry=true;
    }
    if(!loaded||!entry)return fail("vstupni bod neni ve spustitelnem segmentu");
    out=img;return true;
}
}
