// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

namespace boot_volume {
inline constexpr uint8_t TAG[6]={'E','I','D','v','1',0};
inline bool equal(const uint8_t* a,const uint8_t* b,unsigned n){
    for(unsigned i=0;i<n;i++)if(a[i]!=b[i])return false;
    return true;
}
inline bool nonzero(const uint8_t* p,unsigned n){
    for(unsigned i=0;i<n;i++)if(p[i])return true;
    return false;
}
// Parse a bounded sequence of UEFI device-path nodes. The supplied bytes
// must belong to firmware's DevicePath protocol. No unaligned struct access.
inline bool gpt_guid(const uint8_t* p,unsigned size,uint8_t out[16]){
    if(!p||size<4)return false;
    bool found=false;uint8_t candidate[16]{};
    for(unsigned off=0;off<=size-4;){
        unsigned n=p[off+2]|unsigned(p[off+3])<<8;
        if(n<4||n>size-off)return false;
        unsigned type=p[off],sub=p[off+1];
        if(type==0x7f){
            if(sub!=0xff||n!=4||!found)return false;
            for(unsigned i=0;i<16;i++)out[i]=candidate[i];
            return true;
        }
        if(type==4&&sub==1){
            if(n!=42||found||p[off+40]!=2||p[off+41]!=2||
               !nonzero(p+off+24,16))return false;
            for(unsigned i=0;i<16;i++)candidate[i]=p[off+24+i];
            found=true;
        }
        off+=n;
    }
    return false;
}
// GPT uses the standard reflected CRC-32 (IEEE), not a security signature.
inline uint32_t crc32(const uint8_t* bytes,uint64_t size,bool header=false){
    uint32_t crc=0xffffffffu;
    for(uint64_t i=0;i<size;i++){
        crc^=(header&&i>=16&&i<20)?0:bytes[i];
        for(unsigned b=0;b<8;b++)crc=(crc>>1)^(0xedb88320u&(0u-(crc&1)));
    }
    return ~crc;
}
inline bool partition_bounds(uint64_t sectors,uint64_t first,uint64_t last){
    return first>0&&first<=last&&last<sectors;
}
}
