// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace xhci_limits {
constexpr uint64_t MAX_MMIO=1024*1024;
inline bool fits(uint64_t offset,uint64_t length,uint64_t size){
    return offset<=size&&length<=size-offset;
}
inline uint64_t register_span(uint32_t caplen,uint32_t hcs1,uint32_t db,uint32_t rt){
    uint32_t ports=hcs1>>24,slots=hcs1&255;
    if(caplen<0x20||!ports||!slots||!((hcs1>>8)&0x7ff)||
       db<caplen||rt<caplen||(db&3)||(rt&31))return 0;
    uint64_t op_end=uint64_t(caplen)+0x400+16*ports;
    uint64_t db_end=uint64_t(db)+4*(slots+1),rt_end=uint64_t(rt)+0x40;
    if(db<op_end||rt<op_end||(db<rt_end&&rt<db_end))return 0;
    uint64_t size=db_end>rt_end?db_end:rt_end;
    if(op_end>size)size=op_end;
    return size<=MAX_MMIO?size:0;
}
inline bool dma_range(uint64_t phys,uint64_t pages,bool ac64){
    if(!phys||!pages||(phys&4095)||pages>UINT64_MAX/4096)return false;
    uint64_t limit=ac64?(1ULL<<52):(1ULL<<32);
    return phys<limit&&pages*4096<=limit-phys;
}
inline unsigned scratchpads(uint32_t hcs2){return ((hcs2>>27)&31)|(((hcs2>>21)&31)<<5);}
inline uint32_t ep0_packet(uint32_t speed,uint8_t value){
    if(speed>=4)return value==9?512:0;
    if(speed==3)return value==64?64:0;
    if(speed==2)return value==8?8:0;
    if(speed==1&&(value==8||value==16||value==32||value==64))return value;
    return 0;
}
inline bool descriptors(const uint8_t* p,size_t n){
    if(!p||n<9||n>2048||p[0]<9||p[1]!=2||
       (size_t(p[2])|(size_t(p[3])<<8))!=n||!p[5])return false;
    for(size_t off=0;off<n;){
        if(n-off<2)return false;
        unsigned len=p[off],type=p[off+1];
        if(len<2||len>n-off)return false;
        if((type==4&&len<9)||(type==5&&len<7)||(type==2&&(off||len<9)))return false;
        if(type==5){
            unsigned addr=p[off+2],mps=(p[off+4]|unsigned(p[off+5])<<8)&0x7ff;
            if(!(addr&15)||(addr&0x70)||!mps||mps>1024)return false;
        }
        off+=len;
    }
    return true;
}
}
