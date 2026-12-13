// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../common/acpi_shutdown.h"
#include <cassert>
#include <cstring>
#include <cstdio>

int main() {
    using namespace acpi_shutdown;
    uint8_t f[276]{};
    auto put = [](uint8_t* p, uint64_t v, unsigned n) {
        for (unsigned i=0; i<n; ++i) p[i] = uint8_t(v >> (8*i));
    };
    auto gas = [&](unsigned off, unsigned space, uint64_t addr) {
        f[off]=uint8_t(space); f[off+1]=16; f[off+2]=0; f[off+3]=2;
        put(f+off+4,addr,8);
    };
    std::memcpy(f,"FACP",4); put(f+4,sizeof f,4); f[8]=6;
    f[89]=2; put(f+64,0x604,4); put(f+48,0xb2,4); f[52]=0xf1;
    auto p=ports(f,sizeof f);
    assert(p.valid && p.a==0x604 && !p.b && p.smi==0xb2 && p.enable==0xf1);
    put(f+68,0x604,4); assert(!ports(f,sizeof f).valid);
    put(f+68,0x606,4); assert(ports(f,sizeof f).b==0x606);
    gas(172,1,0x1000); assert(ports(f,sizeof f).a==0x1000);
    gas(172,0,0x1000); assert(!ports(f,sizeof f).valid);
    gas(172,1,0x1001); assert(!ports(f,sizeof f).valid);
    gas(172,1,0x10000); assert(!ports(f,sizeof f).valid);
    gas(172,1,0x1000); f[175]=3; assert(!ports(f,sizeof f).valid); f[175]=2;
    put(f+48,0x1001,4); assert(!ports(f,sizeof f).smi);
    put(f+112,1u<<20,4); assert(!ports(f,sizeof f).valid); put(f+112,0,4);
    f[89]=4; assert(!ports(f,sizeof f).valid); f[89]=2;
    put(f+4,115,4); assert(!ports(f,115).valid);
    assert(!sci_enabled(0xffff) && !sci_enabled(0) && sci_enabled(1));
    assert(sleep_value(0xffff,0,false)==0xc3ff);
    assert(sleep_value(1,5,true)==0x3401);
    std::puts("ACPI shutdown policy passed");
}
