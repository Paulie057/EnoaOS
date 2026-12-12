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
