// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

// Conservative inspection subset for ordinary x86/x64 Windows executables.
// No relocation, import resolution, memory mapping or execution.
namespace pe_image {
enum class Abi { Unknown, I386, X86_64 };
struct Image {
    Abi abi=Abi::Unknown;
    uint64_t base=0,sections=0;
    uint32_t entry=0,image_size=0,headers=0,section_align=0,file_align=0;
    uint16_t count=0,subsystem=0;
    uint32_t directory_mask=0,directories=0,imports_rva=0,imports_size=0,relocs_rva=0,relocs_size=0;
};
struct Section { uint32_t va,virtual_size,raw,raw_size,flags; };
constexpr bool span(uint64_t off,uint64_t n,uint64_t size){return off<=size&&n<=size-off;}
inline uint64_t le(const uint8_t* p,unsigned n){
    uint64_t v=0;for(unsigned i=0;i<n;i++)v|=uint64_t(p[i])<<(8*i);return v;
}
inline bool power2(uint32_t n){return n&&!(n&(n-1));}
inline uint64_t extent(Section s){return s.virtual_size>s.raw_size?s.virtual_size:s.raw_size;}
inline bool overlap(uint64_t a,uint64_t n,uint64_t b,uint64_t m){return n&&m&&a<b+m&&b<a+n;}
inline Section section(const uint8_t* p,const Image& img,unsigned i){
    const auto* s=p+img.sections+uint64_t(i)*40;
    return {uint32_t(le(s+12,4)),uint32_t(le(s+8,4)),uint32_t(le(s+20,4)),
            uint32_t(le(s+16,4)),uint32_t(le(s+36,4))};
}
inline bool validate(const uint8_t* p,uint64_t size,Image& out,const char** error=nullptr){
    out={};Image img{};
    auto fail=[&](const char* reason){if(error)*error=reason;return false;};
    if(error)*error=nullptr;
    if(!p||size<64||p[0]!='M'||p[1]!='Z')return fail("neplatna DOS hlavicka");
    uint64_t pe=le(p+60,4);
    if(pe<64||!span(pe,24,size)||le(p+pe,4)!=0x4550)return fail("neplatna PE signatura");
    const auto* coff=p+pe+4;
    unsigned machine=le(coff,2),optional=le(coff+16,2),flags=le(coff+18,2);
    img.count=le(coff+2,2);
    if(!img.count||img.count>96||!(flags&2)||(flags&0x2000))return fail("neni podporovany PE EXE");
    uint64_t opt=pe+24;
    if(!span(opt,optional,size)||optional<2)return fail("neuplna optional header");
    const auto* h=p+opt;
    unsigned magic=le(h,2);
    bool wide=magic==0x20b;
    if((!wide&&magic!=0x10b)||machine!=(wide?0x8664:0x14c))
        return fail("nepodporovana PE architektura");
    unsigned fixed=wide?112:96;
    if(optional<fixed)return fail("neuplna PE hlavicka");
    img.abi=wide?Abi::X86_64:Abi::I386;
    img.entry=le(h+16,4);
    img.base=le(h+(wide?24:28),wide?8:4);
    img.section_align=le(h+32,4);img.file_align=le(h+36,4);
    img.image_size=le(h+56,4);img.headers=le(h+60,4);
    img.subsystem=le(h+68,2);img.directories=le(h+fixed-4,4);
    uint64_t top=wide?0x0000800000000000ULL:0x100000000ULL;
    if(img.base<0x10000||img.base%65536||img.base>=top||
       !img.image_size||img.image_size>top-img.base)return fail("neplatny image base nebo velikost");
    if(!power2(img.file_align)||img.file_align<512||img.file_align>65536||
       !power2(img.section_align)||img.section_align<4096||img.section_align<img.file_align||
       img.image_size%img.section_align||!img.headers||img.headers%img.file_align||
       img.headers>img.image_size||img.headers>size)return fail("nepodporovane zarovnani PE");
    if(img.directories>16||uint64_t(fixed)+uint64_t(img.directories)*8>optional)
        return fail("poskozena tabulka PE adresaru");
    img.sections=opt+optional;
    if(!span(img.sections,uint64_t(img.count)*40,img.headers))return fail("poskozene PE sekce");
    bool entry=false;
    for(unsigned i=0;i<img.count;i++){
        auto s=section(p,img,i);uint64_t n=extent(s);
        if(!n||s.va%img.section_align||s.va<img.headers||
           !span(s.va,n,img.image_size))return fail("sekce mimo PE obraz");
        if(s.raw_size&&(s.raw<img.headers||s.raw%img.file_align||
           s.raw_size%img.file_align||!span(s.raw,s.raw_size,size)))return fail("sekce mimo soubor");
        for(unsigned j=0;j<i;j++){
            auto t=section(p,img,j);
            if(overlap(s.va,n,t.va,extent(t))||overlap(s.raw,s.raw_size,t.raw,t.raw_size))
                return fail("prekryvajici se PE sekce");
        }
        // Entry must point into file-backed executable bytes, not zero fill.
        if((s.flags&0x20000000)&&img.entry>=s.va&&uint64_t(img.entry-s.va)<s.raw_size)entry=true;
    }
    if(!entry)return fail("PE vstupni bod neni ve spustitelne sekci");
    for(unsigned i=0;i<img.directories;i++){
        uint64_t rva=le(h+fixed+i*8,4),n=le(h+fixed+i*8+4,4);
        if(!rva&&!n)continue;
        if(!rva||!n)return fail("neuplny PE datovy adresar");
        img.directory_mask|=1u<<i;
        if(i==1){img.imports_rva=uint32_t(rva);img.imports_size=uint32_t(n);}
        if(i==5){img.relocs_rva=uint32_t(rva);img.relocs_size=uint32_t(n);}
        // Security directory uses a file offset instead of an RVA.
        if(i==4){if(rva%8||!span(rva,n,size))return fail("certifikat mimo soubor");continue;}
        if(!span(rva,n,img.image_size))return fail("PE adresar mimo obraz");
        bool backed=span(rva,n,img.headers);
        for(unsigned j=0;!backed&&j<img.count;j++){
            auto s=section(p,img,j);
            backed=rva>=s.va&&span(rva-s.va,n,s.raw_size);
        }
        if(!backed)return fail("PE adresar neni kryty souborem");
    }
    out=img;return true;
}

// The Image argument must be obtained by validate() on these same bytes.
// Translate only file-backed RVAs; never dereference mapped addresses.
inline const uint8_t* file_at(const uint8_t* p,uint64_t size,const Image& img,uint64_t rva,uint64_t n){
    if(span(rva,n,img.headers)&&span(rva,n,size))return p+rva;
    for(unsigned i=0;i<img.count;i++){
        auto s=section(p,img,i);
        if(rva>=s.va&&span(rva-s.va,n,s.raw_size)){
            uint64_t off=uint64_t(s.raw)+rva-s.va;
            if(span(off,n,size))return p+off;
        }
    }
    return nullptr;
}
// Static DLL inventory only. Reject unsupported names, missing terminators,
// and unbacked descriptor/thunk addresses. No import calls are resolved.
template<class Visitor>
inline bool import_names(const uint8_t* p,uint64_t size,const Image& img,Visitor visit){
    if(!img.imports_rva)return img.imports_size==0;
    for(unsigned i=0;i<=128;i++){
        uint64_t off=uint64_t(i)*20;
        if(!span(off,20,img.imports_size))return false;
        auto* d=file_at(p,size,img,uint64_t(img.imports_rva)+off,20);
        if(!d)return false;
        bool zero=true;
        for(unsigned j=0;j<20;j++)if(d[j])zero=false;
        if(zero)return true;
        if(i==128)return false;
        uint64_t name=le(d+12,4),iat=le(d+16,4),ilt=le(d,4);
        unsigned word=img.abi==Abi::X86_64?8:4;
        if(!name||!iat||!file_at(p,size,img,iat,word)||
           (ilt&&!file_at(p,size,img,ilt,word)))return false;
        char dll[129]{};
        unsigned n=0;
        for(;n<sizeof(dll);n++){
            auto* c=file_at(p,size,img,name+n,1);
            if(!c)return false;
            if(!*c)break;
            if(n==sizeof(dll)-1||!((*c>='a'&&*c<='z')||(*c>='A'&&*c<='Z')||
                (*c>='0'&&*c<='9')||*c=='.'||*c=='_'||*c=='-'))return false;
            dll[n]=char(*c);
        }
        if(!n||n==sizeof(dll))return false;
        visit(dll);
    }
    return false;
}
}
