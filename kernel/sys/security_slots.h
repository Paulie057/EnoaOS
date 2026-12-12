// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include "security_defs.h"

namespace security_defs {
// A/B copies are independent complete signed manifests, not a mutable
// pointer file. This is a recovery selector, not a durable rollback counter.
struct SlotBytes { const uint8_t* data=nullptr; size_t size=0; };
enum class SlotChoice { None, A, B, Conflict };
struct Selection {
    SlotChoice choice=SlotChoice::None;
    Status a=Status::Format,b=Status::Format;
    uint64_t sequence=0;
};
inline Selection select_slots(SlotBytes a,SlotBytes b,const uint8_t* key,uint64_t floor){
    Selection r;
    Verified x,y;
    r.a=verify(a.data,a.size,key,floor,x);
    r.b=verify(b.data,b.size,key,floor,y);
    bool av=r.a==Status::Valid,bv=r.b==Status::Valid;
    if(!av&&!bv)return r;
    if(av&&bv&&x.sequence()==y.sequence()){
        // Both signatures are valid, but the same sequence must describe
        // the same digest set. Never resolve a signed conflict by guessing.
        if(x.count()!=y.count()){r.choice=SlotChoice::Conflict;return r;}
        size_t n=size_t(x.count())*DIGEST;
        for(size_t i=0;i<n;i++)if(a.data[HEADER+i]!=b.data[HEADER+i]){
            r.choice=SlotChoice::Conflict;return r;
        }
    }
    bool use_a=av&&(!bv||x.sequence()>=y.sequence());
    r.choice=use_a?SlotChoice::A:SlotChoice::B;
    r.sequence=use_a?x.sequence():y.sequence();
    return r;
}
}
