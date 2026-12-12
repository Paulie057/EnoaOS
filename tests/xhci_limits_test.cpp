// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../common/xhci_limits.h"
#include <cassert>
#include <cstdio>

int main(){
    using namespace xhci_limits;
    uint32_t caps=(8u<<24)|(1u<<8)|32;
    assert(register_span(0x20,caps,0x2000,0x1000)==0x2084);
    assert(!register_span(0x10,caps,0x2000,0x1000));
    assert(!register_span(0x20,caps,0xfffffffc,0x1000));
    assert(!register_span(0x20,caps,0x1000,0x1000));
    assert(!register_span(0x20,0,0x2000,0x1000));
    assert(fits(8,4,12)&&!fits(8,5,12)&&!fits(UINT64_MAX,8,12));
    assert(dma_range(0xfffff000,1,false)&&!dma_range(0xfffff000,2,false));
    assert(dma_range(1ULL<<32,1,true)&&!dma_range(1ULL<<32,1,false));
    assert(!dma_range(0,1,true)&&!dma_range(0x1001,1,true));
    assert(!dma_range(0x1000,UINT64_MAX,true));
    assert(scratchpads((3u<<27)|(2u<<21))==67);
    assert(ep0_packet(4,9)==512&&!ep0_packet(4,255));
    assert(ep0_packet(1,16)==16&&!ep0_packet(1,17));
    assert(ep0_packet(2,8)==8&&!ep0_packet(3,8));
    uint8_t desc[]={9,2,25,0,1,1,0,0x80,50,9,4,0,0,1,3,1,1,0,7,5,0x81,3,8,0,10};
    assert(descriptors(desc,sizeof desc));
    for(size_t n=0;n<sizeof desc;n++)assert(!descriptors(desc,n));
    desc[9]=8;assert(!descriptors(desc,sizeof desc));desc[9]=9;
    desc[18]=6;assert(!descriptors(desc,sizeof desc));desc[18]=7;
    desc[20]=0x80;assert(!descriptors(desc,sizeof desc));desc[20]=0x81;
    desc[22]=0;assert(!descriptors(desc,sizeof desc));
    puts("PASS: xHCI register bounds, DMA width, scratchpads and descriptor validation");
}
