// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../common/firmware_validation.h"
#include <cassert>
#include <cstdio>

int main(){
    using namespace firmware;
    enoa::MemRegion map[]={{0x1000,0x1000,enoa::MEM_ACPI_RECLAIM,0},
        {0x2000,0x1000,enoa::MEM_ACPI_NVS,0},{0x3000,0x1000,enoa::MEM_USABLE,0}};
    assert(acpi_range(map,3,0x1ff0,32));
    assert(!acpi_range(map,3,0x2ff0,32));
    assert(!acpi_range(map,3,0x900,32));
    assert(!acpi_range(map,3,UINT64_MAX,2));
    assert(!acpi_range(map,3,0x1000,0));
    assert(root_layout(44,true)&&root_layout(40,false));
    assert(!root_layout(35,true)&&!root_layout(40,true)&&!table_length(0xffffffff));
    uint8_t madt[52]{};madt[4]=52;madt[44]=0;madt[45]=8;
    assert(madt_layout(madt,sizeof madt));
    madt[45]=7;assert(!madt_layout(madt,sizeof madt));
    madt[45]=9;assert(!madt_layout(madt,sizeof madt));
    madt[45]=0;assert(!madt_layout(madt,sizeof madt));
    madt[44]=1;madt[45]=8;assert(!madt_layout(madt,sizeof madt));
    madt[44]=99;assert(madt_layout(madt,sizeof madt));
    uint8_t aml[]={0x08,'_','S','5','_',0x12,6,2,0x0a,5,0x0a,5};
    uint16_t a=0,b=0;
    assert(s5_package(aml,sizeof aml,a,b)&&a==5&&b==5);
    for(size_t n=0;n<sizeof aml;n++)assert(!s5_package(aml,n,a,b));
    aml[9]=8;assert(!s5_package(aml,sizeof aml,a,b));aml[9]=5;
    aml[6]=0xff;assert(!s5_package(aml,sizeof aml,a,b));
    assert(framebuffer(1920,1080,1920,1,0xe0000000,1920ULL*1080*4));
    assert(!framebuffer(1920,1080,1919,1,0xe0000000,1920ULL*1080*4));
    assert(!framebuffer(1920,1080,1920,2,0xe0000000,1920ULL*1080*4));
    assert(!framebuffer(1920,1080,1920,1,0xe0000000,4096));
    assert(!framebuffer(1920,1080,1920,1,HHDM_LIMIT-4096,1920ULL*1080*4));
    assert(!gop_geometry(0,0,0,0)&&!gop_geometry(1920,1080,UINT32_MAX,0));
    puts("PASS: bounded firmware table, MADT, static S5 and GOP validation");
}
