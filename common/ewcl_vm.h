// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

namespace ewcl_vm {
constexpr uint32_t PAGE=4096, GRANULARITY=65536;
constexpr uint32_t BASE=0x90000000u, TOP=0x94000000u;
constexpr uint32_t MAX_BYTES=16*1024*1024, MAX_BLOCK=4*1024*1024;
constexpr unsigned MAX_REGIONS=32;
constexpr uint32_t COMMIT_RESERVE=0x3000, RELEASE=0x8000;
constexpr uint32_t READONLY=2, READWRITE=4;
struct Region {uint32_t base=0,size=0;};
struct Regions {
    Region entries[MAX_REGIONS]{};
    uint32_t used=0;
    int find(uint32_t base)const{
        for(unsigned i=0;i<MAX_REGIONS;i++)if(entries[i].size&&entries[i].base==base)return int(i);
        return -1;
    }
    template<class Available,class Map,class Unmap>
    uint32_t allocate(uint32_t size,uint32_t protect,Available available,Map map,Unmap unmap){
        if(!size||size>MAX_BLOCK||(protect!=READONLY&&protect!=READWRITE))return 0;
        size=(size+PAGE-1)&~(PAGE-1);
        if(size>MAX_BYTES-used)return 0;
        unsigned slot=0;
        while(slot<MAX_REGIONS&&entries[slot].size)++slot;
        if(slot==MAX_REGIONS)return 0;
        for(uint32_t base=BASE;base<=TOP-size;base+=GRANULARITY){
            bool free=true;
            for(uint32_t off=0;off<size;off+=PAGE)if(!available(base+off)){free=false;break;}
            if(!free)continue;
            uint32_t off=0;
            for(;off<size;off+=PAGE)if(!map(base+off,protect))break;
            if(off!=size){
                while(off){off-=PAGE;unmap(base+off);}
                return 0;
            }
            entries[slot]={base,size};used+=size;return base;
        }
        return 0;
    }
    template<class Unmap>
    bool release(uint32_t base,Unmap unmap){
        int i=find(base);if(i<0)return false;
        auto r=entries[i];
        for(uint32_t off=0;off<r.size;off+=PAGE)unmap(r.base+off);
        used-=r.size;entries[i]={};return true;
    }
};
}
