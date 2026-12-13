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
// Block I/O uses 512-byte units even when GPT uses native 4 KiB LBAs.
constexpr unsigned gpt_units(unsigned logical){
    return logical==0||logical==512?1:logical==4096?8:0;
}
inline bool native_geometry(uint64_t sectors,unsigned logical,uint64_t& native,unsigned& units){
    native=0;units=gpt_units(logical);
    if(!units||sectors%units||sectors/units<3)return false;
    native=sectors/units;return true;
}
inline bool native_partition(uint64_t sectors,unsigned logical,uint64_t first,uint64_t last,
                             uint64_t& start,uint64_t& count){
    start=count=0;
    uint64_t native=0;unsigned units=0;
    if(!native_geometry(sectors,logical,native,units)||!partition_bounds(native,first,last))return false;
    start=first*units;count=(last-first+1)*units;
    return count<=sectors-start;
}
inline bool installer_sector_supported(unsigned logical){return gpt_units(logical)==1;}
enum class GptEntries { Valid, Layout, Bounds, ZeroGuid, DuplicateGuid, Overlap };
inline uint64_t read_le64(const uint8_t* p){
    uint64_t v=0;for(unsigned i=0;i<8;i++)v|=uint64_t(p[i])<<(8*i);return v;
}
// Validate the entire bounded, CRC-checked primary table before publishing
// any partition. Unused entries (zero type GUID) are ignored. Inclusive LBAs.
inline GptEntries validate_gpt_entries(const uint8_t* data,uint64_t bytes,
                                      uint32_t count,uint32_t stride,
                                      uint64_t sectors,uint64_t first_usable,uint64_t last_usable){
    if(!data||!count||count>1024||stride<128||stride>4096||(stride&(stride-1))||
       uint64_t(count)*stride>bytes||!partition_bounds(sectors,first_usable,last_usable))
        return GptEntries::Layout;
    for(uint32_t i=0;i<count;i++){
        const auto* a=data+uint64_t(i)*stride;
        if(!nonzero(a,16))continue;
        uint64_t first=read_le64(a+32),last=read_le64(a+40);
        if(!partition_bounds(sectors,first,last)||first<first_usable||last>last_usable)
            return GptEntries::Bounds;
        if(!nonzero(a+16,16))return GptEntries::ZeroGuid;
        for(uint32_t j=0;j<i;j++){
            const auto* b=data+uint64_t(j)*stride;
            if(!nonzero(b,16))continue;
            if(equal(a+16,b+16,16))return GptEntries::DuplicateGuid;
            if(first<=read_le64(b+40)&&read_le64(b+32)<=last)return GptEntries::Overlap;
        }
    }
    return GptEntries::Valid;
}
inline const char* gpt_entries_error(GptEntries e){
    switch(e){
    case GptEntries::Layout:return "invalid table layout";
    case GptEntries::Bounds:return "partition outside usable LBAs";
    case GptEntries::ZeroGuid:return "zero partition GUID";
    case GptEntries::DuplicateGuid:return "duplicate partition GUID";
    case GptEntries::Overlap:return "overlapping partitions";
    default:return "valid";
    }
}
}
