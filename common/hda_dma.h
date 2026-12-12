// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

namespace hda_dma {
// Conservative staging for stereo 48 kHz, signed 16-bit PCM only.
// The HDA cyclic buffer contains at least two descriptors. Pad the final
// audio frames with silence before publication. This helper performs no I/O.
constexpr uint16_t FORMAT=0x0011;
constexpr uint32_t ALIGNMENT=128, CHUNK=8192, MAX_BYTES=48000u*4u*8u;
constexpr unsigned MAX_BDL=256;
struct Descriptor {uint64_t address;uint32_t bytes,flags;};
static_assert(sizeof(Descriptor)==16);
struct Layout {uint32_t cyclic_bytes=0,padding_bytes=0;uint16_t entries=0;};
inline bool layout(uint32_t pcm_bytes,Layout& out){
    out={};
    if(!pcm_bytes||pcm_bytes>MAX_BYTES||(pcm_bytes&3))return false;
    uint32_t total=(pcm_bytes+ALIGNMENT-1)&~(ALIGNMENT-1);
    if(total<2*ALIGNMENT)total=2*ALIGNMENT;
    unsigned n=(total+CHUNK-1)/CHUNK;
    if(n<2)n=2;
    if(n>MAX_BDL)return false;
    out={total,total-pcm_bytes,uint16_t(n)};
    return true;
}
inline bool range(uint64_t base,uint64_t bytes,bool dma64){
    if(!base||!bytes||(base&(ALIGNMENT-1)))return false;
    uint64_t limit=dma64?(1ULL<<52):(1ULL<<32);
    return base<limit&&bytes<=limit-base;
}
inline bool build(uint32_t pcm_bytes,uint64_t data_phys,uint32_t data_capacity,
                  uint64_t bdl_phys,bool dma64,Descriptor* out,unsigned capacity,
                  Layout& result){
    result={};
    Layout l;
    if(!layout(pcm_bytes,l)||!out||capacity<l.entries||capacity>MAX_BDL||
       data_capacity<l.cyclic_bytes||!range(data_phys,l.cyclic_bytes,dma64)||
       !range(bdl_phys,uint64_t(l.entries)*sizeof(Descriptor),dma64))return false;
    const uint64_t bdl_end=bdl_phys+uint64_t(l.entries)*sizeof(Descriptor);
    const uint64_t data_end=data_phys+l.cyclic_bytes;
    if(data_phys<bdl_end&&bdl_phys<data_end)return false;
    uint32_t offset=0;
    for(unsigned i=0;i<l.entries;i++){
        uint32_t left=l.cyclic_bytes-offset;
        // Two entries even for short PCM: first 128 bytes, then remainder.
        uint32_t len=(l.entries==2&&l.cyclic_bytes<=CHUNK&&i==0)?ALIGNMENT:
                     (left>CHUNK?CHUNK:left);
        out[i]={data_phys+offset,len,0}; // no interrupt-on-completion in polling mode
        offset+=len;
    }
    result=l;return true;
}
}
