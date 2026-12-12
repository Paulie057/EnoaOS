// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../common/boot_volume.h"
#include <cassert>
#include <cstdio>
#include <cstring>

int main(){
    using namespace boot_volume;
    uint8_t path[50]{};
    // A generic four-byte node, a GPT hard-drive node, then End Entire.
    path[0]=1;path[1]=1;path[2]=4;
    auto* hd=path+4;
    hd[0]=4;hd[1]=1;hd[2]=42;
    for(unsigned i=0;i<16;i++)hd[24+i]=uint8_t(i+1);
    hd[40]=2;hd[41]=2;
    path[46]=0x7f;path[47]=0xff;path[48]=4;
    uint8_t out[16]{};
    assert(gpt_guid(path,sizeof path,out)&&equal(out,hd+24,16));
    for(unsigned n=0;n<sizeof path;n++)assert(!gpt_guid(path,n,out));
    hd[2]=0;assert(!gpt_guid(path,sizeof path,out));hd[2]=42;
    hd[41]=1;assert(!gpt_guid(path,sizeof path,out));hd[41]=2;
    path[47]=1;assert(!gpt_guid(path,sizeof path,out));path[47]=0xff;
    uint8_t duplicate[92]{};
    memcpy(duplicate,path,46);memcpy(duplicate+46,hd,42);
    memcpy(duplicate+88,path+46,4);
    assert(!gpt_guid(duplicate,sizeof duplicate,out));
    memset(hd+24,0,16);assert(!gpt_guid(path,sizeof path,out));
    assert(partition_bounds(100,1,99));
    assert(!partition_bounds(100,0,99)&&!partition_bounds(100,99,100)&&
           !partition_bounds(100,50,49)&&!partition_bounds(100,1,UINT64_MAX));
    const uint8_t check[]="123456789";
    assert(crc32(check,9)==0xcbf43926u);
    uint8_t header[92]{};
    auto crc=crc32(header,sizeof header,true);
    header[16]=1;header[17]=2;header[18]=3;header[19]=4;
    assert(crc32(header,sizeof header,true)==crc);
    header[20]=1;assert(crc32(header,sizeof header,true)!=crc);
    uint8_t entries[3*128]{};
    auto put=[](uint8_t* p,uint64_t n){for(unsigned i=0;i<8;i++)p[i]=uint8_t(n>>(8*i));};
    auto entry=[&](unsigned i,unsigned guid,uint64_t first,uint64_t last){
        auto* p=entries+i*128;memset(p,0,128);p[0]=1;p[16]=uint8_t(guid);
        put(p+32,first);put(p+40,last);
    };
    auto validate=[&](){return validate_gpt_entries(entries,sizeof entries,3,128,1000,34,966);};
    entry(0,1,100,199);entry(1,2,34,99);
    assert(validate()==GptEntries::Valid);
    entry(1,2,34,100);assert(validate()==GptEntries::Overlap);
    entry(1,2,110,120);assert(validate()==GptEntries::Overlap);
    entry(1,2,34,200);assert(validate()==GptEntries::Overlap);
    entry(1,1,200,300);assert(validate()==GptEntries::DuplicateGuid);
    entry(1,0,200,300);assert(validate()==GptEntries::ZeroGuid);
    entry(1,2,200,967);assert(validate()==GptEntries::Bounds);
    entry(1,2,33,99);assert(validate()==GptEntries::Bounds);
    entry(1,2,200,199);assert(validate()==GptEntries::Bounds);
    entry(1,2,200,966);assert(validate()==GptEntries::Valid);
    entry(2,3,300,301);assert(validate()==GptEntries::Overlap);
    entries[256]=0;assert(validate()==GptEntries::Valid);
    assert(validate_gpt_entries(entries,sizeof entries-1,3,128,1000,34,966)==GptEntries::Layout);
    assert(validate_gpt_entries(entries,sizeof entries,3,127,1000,34,966)==GptEntries::Layout);
    assert(validate_gpt_entries(entries,sizeof entries,1025,128,1000,34,966)==GptEntries::Layout);
    assert(validate_gpt_entries(entries,sizeof entries,3,128,1000,967,966)==GptEntries::Layout);
    uint64_t native=0,start=0,length=0;unsigned units=0;
    assert(native_geometry(131072,4096,native,units)&&native==16384&&units==8);
    assert(native_geometry(131072,512,native,units)&&native==131072&&units==1);
    assert(native_geometry(131072,0,native,units)&&units==1);
    assert(!native_geometry(131073,4096,native,units));
    assert(!native_geometry(16,4096,native,units));
    assert(!native_geometry(131072,2048,native,units));
    assert(native_partition(131072,4096,256,1023,start,length)&&start==2048&&length==6144);
    assert(native_partition(131072,512,256,1023,start,length)&&start==256&&length==768);
    assert(!native_partition(131072,4096,256,16384,start,length));
    assert(!native_partition(131072,4096,1023,256,start,length));
    assert(!native_partition(131072,4096,0,1,start,length));
    assert(native_partition(UINT64_MAX-7,4096,1,(UINT64_MAX-7)/8-1,start,length)&&
           start==8&&length==UINT64_MAX-15);
    assert(installer_sector_supported(0)&&installer_sector_supported(512));
    assert(!installer_sector_supported(4096)&&!installer_sector_supported(2048));
    std::puts("PASS: bounded firmware GPT identity, whole-table integrity and native LBA translation");
}
