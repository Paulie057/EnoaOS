// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

namespace pci_config {
constexpr uint32_t address(uint8_t bus,uint8_t slot,uint8_t func,uint8_t off){
    return 0x80000000u|(uint32_t(bus)<<16)|(uint32_t(slot&31)<<11)|(uint32_t(func&7)<<8)|(off&0xfc);
}
// Decode only assigned BARs belonging to the requested header type.
// The upper half of a 64-bit BAR is not an independent BAR. No destructive
// sizing writes, resource assignment, or ECAM access are performed here.
template<class Read>
uint64_t bar(uint8_t header,int index,Read read){
    unsigned type=header&0x7f;
    int count=type==0?6:type==1?2:0;
    if(index<0||index>=count)return 0;
    for(int i=0;i<count;){
        uint32_t lo=read(uint8_t(0x10+4*i));
        if(lo==0xffffffffu)return 0;
        bool io=lo&1;
        unsigned kind=(lo>>1)&3;
        bool wide=!io&&kind==2;
        if(wide&&i+1>=count)return 0;
        if(i==index){
            if(io)return lo&~3u;
            if(kind==1||kind==3)return 0;
            uint64_t value=lo&~15u;
            if(wide)value|=uint64_t(read(uint8_t(0x14+4*i)))<<32;
            return value<(1ULL<<52)?value:0;
        }
        if(wide&&i+1==index)return 0;
        i+=wide?2:1;
    }
    return 0;
}
}
