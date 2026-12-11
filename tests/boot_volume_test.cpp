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
    std::puts("PASS: bounded firmware GPT identity parser and partition range validation");
}
