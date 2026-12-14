// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../common/platform_acpi.h"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace platform_acpi;
void put(uint8_t* p,uint64_t v,unsigned n){for(unsigned i=0;i<n;i++)p[i]=uint8_t(v>>(i*8));}
void window(uint8_t* p,uint64_t base,unsigned seg,unsigned first,unsigned last){
    put(p,base,8);put(p+8,seg,2);p[10]=first;p[11]=last;
}
int main(){
    uint8_t f[116]{};memcpy(f,"FACP",4);put(f+4,sizeof f,4);f[8]=6;f[45]=2;
    put(f+109,0x22,2);put(f+112,(1u<<20)|(1u<<21),4);
    auto p=power(f,sizeof f);
    assert(p.present&&p.boot_arch_known&&p.profile==2&&p.boot_arch==0x22&&p.reduced()&&p.low_power_s0());
    assert(p.legacy_i8042_allowed());
    put(f+109,0,2);assert(!power(f,sizeof f).legacy_i8042_allowed());
    put(f+109,0x22,2);
    assert(Power{}.legacy_i8042_allowed());
    assert(!strcmp(profile_name(p.profile),"mobile")&&!strcmp(profile_name(255),"unknown"));
    assert(!power(f,sizeof f-1).present);
    f[8]=1;assert(!power(f,sizeof f).boot_arch_known);f[0]=0;assert(!power(f,sizeof f).present);
    uint8_t m[76]{};memcpy(m,"MCFG",4);put(m+4,sizeof m,4);
    window(m+44,0xe0000000,0,0,127);window(m+60,0xe0000000,0,128,255);
    auto t=mcfg(m,sizeof m);
    assert(t.state==Mcfg::Valid&&t.count==2);
    assert(start(t.windows[1])==0xe8000000&&end(t.windows[1])==0xf0000000);
    for(size_t n=0;n<sizeof m;n++)assert(mcfg(m,n).state==Mcfg::Invalid);
    assert(mcfg(nullptr,0).state==Mcfg::Absent);
    m[70]=127;assert(mcfg(m,sizeof m).state==Mcfg::Invalid);m[70]=128;
    m[71]=127;assert(mcfg(m,sizeof m).state==Mcfg::Invalid);m[71]=255;
    m[72]=1;assert(mcfg(m,sizeof m).state==Mcfg::Invalid);m[72]=0;
    m[36]=1;assert(mcfg(m,sizeof m).state==Mcfg::Invalid);m[36]=0;
    window(m+60,(1ULL<<52)-0x100000,1,0,1);assert(mcfg(m,sizeof m).state==Mcfg::Invalid);
    window(m+60,0xe0000000,1,0,1);assert(mcfg(m,sizeof m).state==Mcfg::Invalid);
    window(m+60,0xf0000000,1,0,1);assert(mcfg(m,sizeof m).state==Mcfg::Valid);
    uint8_t full[276]{};memcpy(full,"FACP",4);put(full+4,sizeof full,4);full[8]=6;
    auto reg=[&](unsigned off,unsigned space,unsigned width,unsigned access,uint64_t addr){
        full[off]=space;full[off+1]=width;full[off+2]=0;full[off+3]=access;put(full+off+4,addr,8);
    };
    put(full+112,(1u<<10),4);reg(116,1,8,1,0xcf9);
    put(full+76,0x608,4);full[91]=4;
    auto fixed=fixed_power(full,sizeof full);
    assert(fixed.reset.state==RegState::Io&&fixed.reset.address==0xcf9);
    assert(fixed.pm_timer.state==RegState::Io&&fixed.pm_timer.address==0x608&&fixed.timer_bits==24);
    reg(208,1,32,3,0x408);
    fixed=fixed_power(full,sizeof full);assert(fixed.pm_timer.address==0x408);
    reg(208,1,24,3,0x408);assert(fixed_power(full,sizeof full).pm_timer.state==RegState::Io);
    reg(208,1,24,3,0xffff);assert(fixed_power(full,sizeof full).pm_timer.state==RegState::Invalid);
    reg(208,0,32,3,0xfed00008);assert(fixed_power(full,sizeof full).pm_timer.state==RegState::Memory);
    full[210]=1;assert(fixed_power(full,sizeof full).pm_timer.state==RegState::Invalid);full[210]=0;
    reg(208,2,32,3,0x408);assert(fixed_power(full,sizeof full).pm_timer.state==RegState::Unsupported);
    reg(208,0,32,3,(1ULL<<52));assert(fixed_power(full,sizeof full).pm_timer.state==RegState::Invalid);
    put(full+112,(1u<<20)|(1u<<10),4);
    reg(244,1,8,1,0x600);reg(256,0,8,1,0xfed00000);
    fixed=fixed_power(full,sizeof full);
    assert(fixed.sleep_control.state==RegState::Io&&fixed.sleep_status.state==RegState::Memory);
    assert(fixed.pm_timer.state==RegState::Absent&&!fixed.timer_bits);
    reg(244,1,8,2,0x600);assert(fixed_power(full,sizeof full).sleep_control.state==RegState::Invalid);
    reg(244,1,8,1,0x600);put(full+4,255,4);
    assert(fixed_power(full,255).sleep_control.state==RegState::Absent);
    assert(timer_delta(0xfffff0,0x10,24)==32);
    assert(timer_delta(0xfffffff0,0x10,32)==32);
    assert(timer_delta(5,5,24)==0&&timer_delta(1,2,16)==0);
    puts("PASS: FADT capabilities, MCFG and fixed power register validation");
}
