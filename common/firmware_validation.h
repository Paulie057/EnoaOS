// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include "bootinfo.h"
#include <stddef.h>

namespace firmware {
constexpr uint64_t MAX_ACPI_TABLE=1024*1024;
constexpr uint64_t MAX_RSDP=4096;
constexpr uint64_t HHDM_LIMIT=1ULL<<47;
inline bool checksum(const uint8_t* bytes,size_t n){
    uint8_t sum=0;for(size_t i=0;i<n;i++)sum+=bytes[i];return sum==0;
}
inline uint32_t le32(const uint8_t* p){
    return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;
}
// Only firmware-declared ACPI memory is dereferenced. Adjacent descriptors
// may cover a table; holes, usable memory and MMIO/reserved types do not.
inline bool acpi_range(const enoa::MemRegion* regions,uint64_t count,uint64_t addr,uint64_t n){
    if(!regions||!addr||!n||addr>=HHDM_LIMIT||n>HHDM_LIMIT-addr)return false;
    uint64_t end=addr+n;
    while(addr<end){
        uint64_t next=addr;
        for(uint64_t i=0;i<count;i++){
            const auto& r=regions[i];
            if(r.type!=enoa::MEM_ACPI_RECLAIM&&r.type!=enoa::MEM_ACPI_NVS)continue;
            if(r.base<=addr&&r.length<=HHDM_LIMIT-r.base&&addr-r.base<r.length){
                uint64_t stop=r.base+r.length;
                if(stop>next)next=stop;
            }
        }
        if(next==addr)return false;
        addr=next;
    }
    return true;
}
inline bool table_length(uint32_t n){return n>=36&&n<=MAX_ACPI_TABLE;}
inline bool root_layout(uint32_t n,bool xsdt){
    return table_length(n)&&(n-36)%(xsdt?8:4)==0;
}
inline bool madt_layout(const uint8_t* p,size_t n){
    if(!p||n<44||!table_length(n)||le32(p+4)!=n)return false;
    for(size_t off=44;off<n;){
        if(n-off<2)return false;
        unsigned type=p[off],len=p[off+1];
        unsigned minimum=type==0?8:type==1?12:type==2?10:type==5?12:2;
        if(len<minimum||len>n-off)return false;
        off+=len;
    }
    return true;
}
// Recognize only the narrow, static AML Name(_S5_, Package(...)) pattern.
// The package length includes its own encoding bytes. No AML execution.
inline bool s5_package(const uint8_t* p,size_t n,uint16_t& a,uint16_t& b){
    if(!p)return false;
    for(size_t i=1;i+5<n;i++){
        if(p[i]!='_'||p[i+1]!='S'||p[i+2]!='5'||p[i+3]!='_'||p[i+4]!=0x12)continue;
        if(p[i-1]!=0x08&&!(i>=2&&p[i-2]==0x08&&p[i-1]==0x5c))continue;
        size_t start=i+5;
        unsigned follow=p[start]>>6,encoded=follow+1;
        if(encoded>n-start)continue;
        uint32_t length=p[start]&(follow?15:63);
        for(unsigned j=0;j<follow;j++)length|=uint32_t(p[start+1+j])<<(4+8*j);
        if(length<=encoded||length>n-start)continue;
        size_t pos=start+encoded,end=start+length;
        if(p[pos++]<2)continue;
        auto integer=[&](uint16_t& out){
            if(pos>=end)return false;
            uint8_t op=p[pos++];
            if(op<=1){out=op;return true;}
            if(op==0x0a&&pos<end){out=p[pos++];return out<=7;}
            return false;
        };
        uint16_t x=0,y=0;
        if(integer(x)&&integer(y)){a=x;b=y;return true;}
    }
    return false;
}
inline bool gop_geometry(uint32_t w,uint32_t h,uint32_t stride,uint32_t format){
    return w>=640&&h>=480&&w<=7680&&h<=4320&&stride>=w&&stride<=16384&&format<=1;
}
inline bool framebuffer(uint32_t w,uint32_t h,uint32_t stride,uint32_t format,
                        uint64_t base,uint64_t size){
    if(!gop_geometry(w,h,stride,format)||!base||base>=HHDM_LIMIT)return false;
    uint64_t bytes=uint64_t(stride)*4*h;
    return bytes<=size&&bytes<=HHDM_LIMIT-base;
}
}
