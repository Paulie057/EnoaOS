// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace platform_acpi {
inline uint32_t le(const uint8_t* p,unsigned n){
    uint32_t v=0;for(unsigned i=0;i<n;i++)v|=uint32_t(p[i])<<(8*i);return v;
}
inline uint64_t le64(const uint8_t* p){
    return uint64_t(le(p,4))|(uint64_t(le(p+4,4))<<32);
}
inline bool signature(const uint8_t* p,const char* sig){
    for(unsigned i=0;i<4;i++)if(p[i]!=uint8_t(sig[i]))return false;
    return true;
}
struct Power {
    bool present=false,boot_arch_known=false;
    uint8_t profile=0;
    uint16_t boot_arch=0;
    uint32_t flags=0;
    bool reduced() const{return flags&(1u<<20);}
    bool low_power_s0() const{return flags&(1u<<21);}
    // Older/missing FADT information retains the bounded legacy probe.
    bool legacy_i8042_allowed() const{return !boot_arch_known||(boot_arch&2);}
};
// Only called for authenticated-by-checksum ACPI tables already mapped
// by discovery. No AML methods are executed and no register is written.
inline Power power(const uint8_t* p,size_t n){
    if(!p||n<116||!signature(p,"FACP")||le(p+4,4)!=n)return {};
    Power out;
    out.present=true;out.profile=p[45];out.flags=le(p+112,4);
    if(p[8]>=3){out.boot_arch_known=true;out.boot_arch=uint16_t(le(p+109,2));}
    return out;
}
inline const char* profile_name(unsigned v){
    switch(v){
    case 0:return "unspecified";case 1:return "desktop";case 2:return "mobile";
    case 3:return "workstation";case 4:return "enterprise-server";
    case 5:return "soho-server";case 6:return "appliance";
    case 7:return "performance-server";case 8:return "tablet";
    default:return "unknown";
    }
}
// FADT fixed-register inventory. A valid descriptor is not evidence that
// the register is accessible or that AML power methods have been executed.
enum class RegState:uint8_t {Absent,Invalid,Io,Memory,Unsupported};
struct Register {
    RegState state=RegState::Absent;
    uint64_t address=0;
};
inline const char* register_state(RegState s){
    switch(s){case RegState::Io:return "io";case RegState::Memory:return "memory";
    case RegState::Invalid:return "invalid";case RegState::Unsupported:return "unsupported";
    default:return "absent";}
}
inline Register gas(const uint8_t* p,size_t n,size_t off,unsigned width,unsigned bytes){
    if(!p||off>n||n-off<12)return {};
    const auto* r=p+off;
    uint64_t addr=le64(r+4);
    if(!addr)return {};
    unsigned access=bytes==1?1:bytes==2?2:3;
    if(r[1]!=width||r[2]||(r[3]&&r[3]!=access))return {RegState::Invalid,0};
    if(r[0]==1){
        if(addr>65536-bytes)return {RegState::Invalid,0};
        return {RegState::Io,addr};
    }
    if(r[0]==0){
        constexpr uint64_t limit=1ULL<<52;
        if(addr>=limit||bytes>limit-addr||(addr&(bytes-1)))return {RegState::Invalid,0};
        return {RegState::Memory,addr};
    }
    return {RegState::Unsupported,0};
}
struct FixedPower {
    Register reset,sleep_control,sleep_status,pm_timer;
    unsigned timer_bits=0;
};
inline FixedPower fixed_power(const uint8_t* p,size_t n){
    FixedPower out;
    auto f=power(p,n);
    if(!f.present)return out;
    if(f.flags&(1u<<10)){
        if(n>=129)out.reset=gas(p,n,116,8,1);
        else out.reset.state=RegState::Invalid;
    }
    if(f.reduced()){
        out.sleep_control=gas(p,n,244,8,1);
        out.sleep_status=gas(p,n,256,8,1);
        return out; // fixed legacy timer not defined on HW-reduced systems
    }
    out.timer_bits=(f.flags&(1u<<8))?32:24;
    if(n>=220&&le64(p+212)){
        // PM_TMR register occupies 32 bits even when only 24 are significant.
        out.pm_timer=gas(p,n,208,32,4);
        if(out.pm_timer.state==RegState::Invalid&&out.timer_bits==24)
            out.pm_timer=gas(p,n,208,24,4);
    }else{
        uint32_t port=le(p+76,4);
        if(port)out.pm_timer=(p[91]==4&&port<=0xfffc)?
            Register{RegState::Io,port}:Register{RegState::Invalid,0};
    }
    return out;
}
inline uint32_t timer_delta(uint32_t before,uint32_t after,unsigned bits){
    if(bits==24)return (after-before)&0xffffffu;
    return bits==32?after-before:0;
}
constexpr unsigned MAX_WINDOWS=32;
struct Window{uint64_t base=0;uint16_t segment=0;uint8_t first=0,last=0;};
struct Mcfg{
    enum State{Absent,Invalid,Valid} state=Absent;
    unsigned count=0;Window windows[MAX_WINDOWS]{};
};
// ECAM base corresponds to bus zero, even for a nonzero first bus.
// Address calculation only. No configuration space mapping or access.
inline uint64_t start(const Window& w){return w.base+(uint64_t(w.first)<<20);}
inline uint64_t end(const Window& w){return w.base+((uint64_t(w.last)+1)<<20);}
inline Mcfg mcfg(const uint8_t* p,size_t n){
    if(!p)return {};
    Mcfg bad;bad.state=Mcfg::Invalid;
    if(n<60||n>44+MAX_WINDOWS*16||(n-44)%16||!signature(p,"MCFG")||le(p+4,4)!=n)return bad;
    for(unsigned i=36;i<44;i++)if(p[i])return bad;
    Mcfg result;result.state=Mcfg::Valid;
    constexpr uint64_t limit=1ULL<<52;
    for(size_t off=44;off<n;off+=16){
        const auto* e=p+off;
        Window w{le64(e),uint16_t(le(e+8,2)),e[10],e[11]};
        if(le(e+12,4)||!w.base||(w.base&0xfffff)||w.first>w.last||
           w.base>=limit||((uint64_t(w.last)+1)<<20)>limit-w.base)return bad;
        for(unsigned i=0;i<result.count;i++){
            const auto& x=result.windows[i];
            if(w.segment==x.segment&&w.first<=x.last&&x.first<=w.last)return bad;
            if(start(w)<end(x)&&start(x)<end(w))return bad;
        }
        result.windows[result.count++]=w;
    }
    return result;
}
}
