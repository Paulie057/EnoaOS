// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../common/ethernet_dma.h"
#include <cassert>
#include <cstdio>
int main(){
    using namespace ethernet_dma;
    uint8_t mac[6]={2,0,0,0,0,1};
    assert(valid_mac(mac));mac[0]=3;assert(!valid_mac(mac));
    for(auto& c:mac)c=0;assert(!valid_mac(mac));assert(!valid_mac(nullptr));
    assert(frame(mac,14,1518)&&!frame(mac,13,1518)&&!frame(nullptr,14,1518));
    assert(!frame(mac,1519,1518));
    assert(mmio(4,0x100000000,0x20000)&&!mmio(1,0x1000,0x100));
    assert(!mmio(6,0x1000,0x100)&&!mmio(0,0,4096));
    assert(!mmio(0,(1ULL<<52)-4096,8192));
    assert(allocation(0x1000,32)&&!allocation(0x1001,32));
    assert(!allocation((1ULL<<52)-4096,2)&&!allocation(4096,UINT64_MAX));
    constexpr uint32_t both=(1u<<29)|(1u<<28);
    assert(realtek_payload(both|64,2048)==60);
    assert(realtek_payload(both|1518,2048)==1514);
    assert(!realtek_payload(both|1519,2048)&&!realtek_payload(both|17,2048));
    assert(!realtek_payload(both|64,63)&&!realtek_payload((1u<<29)|64,2048));
    assert(!realtek_payload(both|(1u<<21)|64,2048)&&!realtek_payload(both|(1u<<31)|64,2048));
    puts("PASS: Ethernet MAC, MMIO/DMA bounds and receive frame validation");
}
