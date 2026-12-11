// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include "pe_image.h"

// First EWCL mapping subset. All operations use RVAs, never guest pointers.
// The caller supplies a fresh isolated address space and owns cleanup on failure.
namespace pe_layout {
constexpr uint64_t PAGE=4096, MAX_IMAGE=32*1024*1024;
constexpr uint32_t W=0x80000000u,X=0x20000000u;
struct Result {uint64_t base=0,entry=0;unsigned pages=0,patches=0;};
inline uint64_t rounded(uint64_t n){return (n+PAGE-1)&~(PAGE-1);}
template<class Map,class Patch>
bool build(const uint8_t* file,uint64_t size,bool move,Map map,Patch patch,Result& out,const char** error){
    out={};pe_image::Image img;
    if(!pe_image::validate(file,size,img,error))return false;
    auto fail=[&](const char* reason){if(error)*error=reason;return false;};
    using pe_image::span;using pe_image::le;
    uint64_t base=img.base+(move?65536:0);
    uint64_t top=img.abi==pe_image::Abi::I386?0xBFEFF000ULL:0x00007FFFFFEFF000ULL;
    if(img.image_size>MAX_IMAGE||base>=top||img.image_size>top-base)
        return fail("EWCL: obraz mimo limit nebo uzivatelsky prostor");
    for(unsigned i=0;i<img.count;i++){
        auto s=pe_image::section(file,img,i);
        if((s.flags&(W|X))==(W|X))return fail("EWCL: zapisovatelna spustitelna sekce");
        if(s.va<rounded(img.headers)||!span(s.va,rounded(pe_image::extent(s)),img.image_size))
            return fail("EWCL: prekryv stranek");
    }
    unsigned word=img.abi==pe_image::Abi::I386?4:8;
    unsigned type=word==4?3:10;
    auto relocations=[&](bool apply,unsigned& count)->bool{
        count=0;
        if(!img.relocs_size)return !move;
        uint64_t prev_end=0;
        for(uint64_t off=0;off<img.relocs_size;){
            auto* h=pe_image::file_at(file,size,img,uint64_t(img.relocs_rva)+off,8);
            if(!h)return false;
            uint64_t page=le(h,4),n=le(h+4,4);
            if(page%PAGE||n<8||n%4||!span(off,n,img.relocs_size))return false;
            for(uint64_t j=8;j<n;j+=2){
                auto* e=pe_image::file_at(file,size,img,uint64_t(img.relocs_rva)+off+j,2);
                if(!e)return false;
                unsigned v=le(e,2),kind=v>>12;
                if(!kind)continue; // ABSOLUTE padding
                uint64_t target=page+(v&0xfff);
                if(kind!=type||target<prev_end||(target%PAGE)+word>PAGE||
                   !span(target,word,img.image_size)||count>=65536)return false;
                // This deliberately narrow subset requires an initialized,
                // section-backed pointer and disjoint ascending fixups.
                bool in_section=false;
                for(unsigned i=0;i<img.count;i++){
                    auto s=pe_image::section(file,img,i);
                    if(target>=s.va&&span(target-s.va,word,s.raw_size)){in_section=true;break;}
                }
                auto* raw=pe_image::file_at(file,size,img,target,word);
                if(!in_section||!raw)return false;
                uint64_t value=le(raw,word);
                if(move){
                    if(value<img.base||value-img.base>=img.image_size)return false;
                    value=base+(value-img.base);
                }
                if(apply&&!patch(base+target,word,value))return false;
                prev_end=target+word;++count;
            }
            off+=n;
        }
        return !move||count!=0;
    };
    unsigned patches=0;
    if(!relocations(false,patches))return fail("EWCL: nepodporovane nebo poskozene relokace");
    Result result{base,base+img.entry,0,0};
    auto region=[&](uint64_t va,uint64_t extent,uint64_t raw,uint64_t bytes,uint32_t flags){
        for(uint64_t off=0;off<rounded(extent);off+=PAGE){
            unsigned n=off<bytes?unsigned(bytes-off>PAGE?PAGE:bytes-off):0;
            const uint8_t* src=n?file+raw+off:nullptr;
            if(!map(base+va+off,flags,src,n))return false;
            ++result.pages;
        }
        return true;
    };
    if(!region(0,img.headers,0,img.headers,0))return fail("EWCL: mapovani hlavicky selhalo");
    for(unsigned i=0;i<img.count;i++){
        auto s=pe_image::section(file,img,i);
        if(!region(s.va,pe_image::extent(s),s.raw,s.raw_size,s.flags))
            return fail("EWCL: mapovani sekce selhalo");
    }
    if(move&&!relocations(true,result.patches))return fail("EWCL: aplikace relokace selhala");
    out=result;return true;
}
}
