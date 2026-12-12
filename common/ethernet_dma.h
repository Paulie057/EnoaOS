// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>
namespace ethernet_dma {
inline bool valid_mac(const uint8_t* mac){
    if(!mac||(mac[0]&1))return false;
    unsigned any=0;for(unsigned i=0;i<6;i++)any|=mac[i];return any!=0;
}
inline bool frame(const void* data,unsigned n,unsigned limit){
    return data&&n>=14&&n<=limit;
}
inline bool mmio(uint32_t raw,uint64_t base,uint64_t span){
    return !(raw&1)&&((raw>>1)&3)!=1&&((raw>>1)&3)!=3&&base&&span&&
           !(base&4095)&&base<(1ULL<<52)&&span<=(1ULL<<52)-base;
}
inline bool allocation(uint64_t base,uint64_t pages){
    return base&&!(base&4095)&&base<(1ULL<<52)&&pages&&pages<=((1ULL<<52)-base)/4096;
}
inline unsigned realtek_payload(uint32_t opts,unsigned capacity){
    constexpr uint32_t first=1u<<29,last=1u<<28,error=1u<<21,own=1u<<31;
    unsigned len=opts&0x3fff;
    return !(opts&(error|own))&&(opts&(first|last))==(first|last)&&
           len>=18&&len<=capacity&&len<=1518?len-4:0;
}
}
