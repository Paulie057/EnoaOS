// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../common/pci_caps.h"
#include <cassert>
#include <cstdio>

int main(){
    using namespace pci_caps;
    uint32_t c[64]{};
    auto rd=[&](uint8_t off){assert(!(off&3));return c[off/4];};
    assert(inspect(0,rd).state==State::Absent);
    c[1]=1u<<20;c[0x34/4]=0x40;
    c[0x40/4]=0x6010u|(2u<<16); // Express endpoint v2, next 0x60
    c[0x4c/4]=3|(4<<4);c[0x50/4]=(2|(2<<4))<<16;
    c[0x60/4]=0x7005u;c[0x70/4]=0x8001u;c[0x80/4]=0x11;
    auto a=inspect(0,rd);
    assert(a.state==State::Valid&&a.count==4&&a.express==0x40&&a.msi==0x60&&a.pm==0x70&&a.msix==0x80);
    assert(a.link_known&&a.version==2&&a.type==0&&a.speed==2&&a.width==2&&a.max_speed==3&&a.max_width==4);
    c[0x80/4]=0x4011;assert(inspect(0,rd).state==State::Malformed);
    c[0x80/4]=0x11;
    c[0x34/4]=0x41;assert(inspect(0,rd).state==State::Malformed);
    c[0x34/4]=0x20;assert(inspect(0,rd).state==State::Malformed);
    c[0x34/4]=0xfc;c[0xfc/4]=0x11;assert(inspect(0,rd).state==State::Malformed);
    c[0x34/4]=0x40;c[0x40/4]=0x4810u|(2u<<16);c[0x48/4]=1;
    assert(inspect(0,rd).state==State::Malformed);
    c[0x40/4]=0x10u|(0x92u<<16); // integrated endpoint, no link registers
    a=inspect(0,rd);assert(a.state==State::Valid&&!a.link_known&&a.type==9);
    c[0x40/4]=0x5005u|(0x180u<<16);c[0x50/4]=1;
    assert(inspect(0,rd).state==State::Malformed); // MSI optional registers overlap next
    assert(inspect(2,rd).state==State::Unsupported);
    c[1]=0xffffffffu;assert(inspect(0,rd).state==State::Malformed);
    puts("PASS: PCI capability traversal, MSI bounds and PCIe link decoding");
}
