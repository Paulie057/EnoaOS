// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include "pe_image.h"

// Read-only static import inventory, per Microsoft PE format.
// No DLL loading, function calls, or IAT writes.
namespace pe_imports {
constexpr unsigned MAX_IMPORTS=4096, MAX_DLLS=128;
struct Symbol {
    char dll[129]{},name[257]{};
    uint16_t ordinal=0,hint=0;
    bool by_ordinal=false;
    uint32_t iat_rva=0;
};
inline bool read_name(const uint8_t* file,uint64_t size,const pe_image::Image& img,
                      uint64_t rva,char* out,unsigned cap,bool dll){
    for(unsigned i=0;i<cap;i++){
        auto* p=pe_image::file_at(file,size,img,rva+i,1);
        if(!p)return false;
        unsigned c=*p;
        if(!c){out[i]=0;return i!=0;}
        if(i+1==cap||c<33||c>126)return false;
        if(dll&&!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||
                  (c>='0'&&c<='9')||c=='.'||c=='_'||c=='-'))return false;
        out[i]=char(c);
    }
    return false;
}
template<class Visitor>
bool scan(const uint8_t* file,uint64_t size,Visitor visit,unsigned& count,const char** error=nullptr){
    count=0;
    pe_image::Image img;
    if(!pe_image::validate(file,size,img,error))return false;
    auto fail=[&](const char* reason){if(error)*error=reason;return false;};
    using pe_image::file_at;using pe_image::le;using pe_image::span;
    if(!img.imports_rva)return true;
    unsigned word=img.abi==pe_image::Abi::I386?4:8;
    uint64_t ordflag=uint64_t(1)<<(word*8-1);
    // Inspect twice: malformed tables never emit a partial successful inventory.
    auto walk=[&](bool emit)->bool{
        unsigned total=0;
        for(unsigned i=0;i<=MAX_DLLS;i++){
            uint64_t off=uint64_t(i)*20;
            if(!span(off,20,img.imports_size))return false;
            auto* d=file_at(file,size,img,uint64_t(img.imports_rva)+off,20);
            if(!d)return false;
            bool zero=true;
            for(unsigned k=0;k<20;k++)if(d[k])zero=false;
            if(zero){if(emit)count=total;return true;}
            if(i==MAX_DLLS)return false;
            uint64_t ilt=le(d,4),iat=le(d+16,4),name=le(d+12,4);
            // Bound imports without a separate lookup table cannot be decoded.
            if(!ilt){if(le(d+4,4))return false;ilt=iat;}
            if(!iat||!ilt||!name||iat%word||ilt%word)return false;
            Symbol symbol{};
            if(!read_name(file,size,img,name,symbol.dll,sizeof symbol.dll,true))return false;
            for(unsigned j=0;;j++){
                uint64_t a=ilt+uint64_t(j)*word,b=iat+uint64_t(j)*word;
                auto* t=file_at(file,size,img,a,word);
                auto* slot=file_at(file,size,img,b,word);
                if(!t||!slot||!span(b,word,img.image_size))return false;
                uint64_t v=le(t,word);
                if(!v){if(le(slot,word))return false;break;}
                if(total>=MAX_IMPORTS)return false;
                symbol.name[0]=0;symbol.hint=symbol.ordinal=0;
                symbol.iat_rva=uint32_t(b);symbol.by_ordinal=(v&ordflag)!=0;
                if(symbol.by_ordinal){
                    if(v&~(ordflag|0xffffULL))return false;
                    symbol.ordinal=uint16_t(v);
                }else{
                    if(v>0x7fffffff||v%2)return false;
                    auto* h=file_at(file,size,img,v,2);
                    if(!h||!read_name(file,size,img,v+2,symbol.name,sizeof symbol.name,false))return false;
                    symbol.hint=uint16_t(le(h,2));
                }
                ++total;
                if(emit)visit(symbol);
            }
        }
        return false;
    };
    if(!walk(false)||!walk(true))return fail("EWCL: poskozene nebo nepodporovane importy funkci");
    return true;
}
}
