// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../common/pci_config.h"
#include <cassert>
#include <cstdio>

int main(){
    using namespace pci_config;
    assert(address(0x12,3,2,0x17)==0x80121a14);
    uint32_t bars[6]={0xe0000004,1,0xc001,0,0x80000000,0xfebf0000};
    auto read=[&](uint8_t off){assert(off>=0x10&&off<=0x24);return bars[(off-0x10)/4];};
    assert(bar(0,0,read)==0x1e0000000ULL);
    assert(!bar(0,1,read));
    assert(bar(0,2,read)==0xc000);
    assert(!bar(0,3,read));
    assert(bar(0,5,read)==0xfebf0000);
    assert(!bar(1,2,read)&&!bar(2,0,read)&&!bar(0,-1,read)&&!bar(0,6,read));
    bars[5]=4;assert(!bar(0,5,read));
    bars[0]=6;assert(!bar(0,0,read));
    bars[0]=0xffffffffu;assert(!bar(0,0,read));
    bars[0]=4;bars[1]=0x100000;assert(!bar(0,0,read));
    puts("PASS: PCI configuration address and bounded assigned BAR decoding");
}
