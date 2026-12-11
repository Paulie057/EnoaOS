// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../common/elf_image.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>

static void put(uint8_t* p,uint64_t value,unsigned n){
    for(unsigned i=0;i<n;i++)p[i]=uint8_t(value>>(i*8));
}
static void fixture(uint8_t* b,bool wide){
    memset(b,0,512);memcpy(b,"\x7f" "ELF",4);b[4]=wide?2:1;b[5]=b[6]=1;
    unsigned h=wide?64:52,p=wide?56:32;
    put(b+16,2,2);put(b+18,wide?62:3,2);put(b+20,1,4);
    put(b+24,0x40100,wide?8:4);put(b+(wide?32:28),h,wide?8:4);
    put(b+(wide?52:40),h,2);put(b+(wide?54:42),p,2);put(b+(wide?56:44),1,2);
    auto* s=b+h;put(s,1,4);
    if(wide){
        put(s+4,5,4);put(s+8,0x100,8);put(s+16,0x40100,8);
        put(s+32,16,8);put(s+40,32,8);put(s+48,0x1000,8);
    }else{
        put(s+4,0x100,4);put(s+8,0x40100,4);
        put(s+16,16,4);put(s+20,32,4);put(s+24,5,4);put(s+28,0x1000,4);
    }
}
int main(){
    using namespace elf_image;
    for(bool wide:{false,true}){
        uint8_t b[512];Image img;
        fixture(b,wide);assert(validate(b,sizeof b,img));
        assert(img.abi==(wide?Abi::X86_64:Abi::I386)&&img.entry==0x40100);
        auto s=segment(b,img,0);assert(s.vaddr==0x40100&&s.filesz==16&&s.memsz==32&&s.flags==5);
        for(unsigned n=0;n<272;n++)assert(!validate(b,n,img));
        b[5]=2;assert(!validate(b,sizeof b,img));fixture(b,wide);
        put(b+18,wide?3:62,2);assert(!validate(b,sizeof b,img));fixture(b,wide);
        put(b+(wide?32:28),~uint64_t(0),wide?8:4);assert(!validate(b,sizeof b,img));fixture(b,wide);
        put(b+(wide?54:42),1,2);assert(!validate(b,sizeof b,img));fixture(b,wide);
        put(b+24,0x50000,wide?8:4);assert(!validate(b,sizeof b,img));fixture(b,wide);
        auto* p=b+(wide?64:52);
        put(p+(wide?8:4),~uint64_t(0)-7,wide?8:4);assert(!validate(b,sizeof b,img));fixture(b,wide);
        put(p+(wide?40:20),1,wide?8:4);assert(!validate(b,sizeof b,img));fixture(b,wide);
        put(p+(wide?16:8),wide?TOP64:TOP32,wide?8:4);assert(!validate(b,sizeof b,img));fixture(b,wide);
        put(p+(wide?4:24),6,4);assert(!validate(b,sizeof b,img));fixture(b,wide);
        put(p,3,4);assert(!validate(b,sizeof b,img));fixture(b,wide);
        put(p+(wide?48:28),3,wide?8:4);assert(!validate(b,sizeof b,img));
    }
    assert(!span(~uint64_t(0)-1,4,~uint64_t(0)));
    std::puts("PASS: ELF32 and ELF64 bounds, architecture, entry and malformed-image validation");
}
