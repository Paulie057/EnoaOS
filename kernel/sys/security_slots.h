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

enum class StageStatus { Ready, InvalidFormat, InvalidSignature, Rollback, Conflict, NoSafeSlot };
struct StagePlan {
    StageStatus status=StageStatus::NoSafeSlot;
    SlotChoice target=SlotChoice::None;
    uint64_t sequence=0;
};
// Plan against ALL authentic on-disk versions, not just versions eligible
// for restoration in the current session. A strictly newer update is required.
// If both existing copies are invalid, refuse to overwrite either blindly.
inline StagePlan plan_stage(SlotBytes candidate,SlotBytes a,bool a_exists,
                            SlotBytes b,bool b_exists,const uint8_t* key,uint64_t session_floor){
    StagePlan r;
    Verified next;
    switch(verify(candidate.data,candidate.size,key,0,next)){
    case Status::Format:r.status=StageStatus::InvalidFormat;return r;
    case Status::Signature:r.status=StageStatus::InvalidSignature;return r;
    case Status::Rollback:r.status=StageStatus::Rollback;return r;
    case Status::Valid:break;
    }
    auto disk=select_slots(a,b,key,0);
    if(disk.choice==SlotChoice::Conflict){r.status=StageStatus::Conflict;return r;}
    if(next.sequence()<=session_floor||next.sequence()<=disk.sequence){
        r.status=StageStatus::Rollback;return r;
    }
    if(disk.choice==SlotChoice::A)r.target=SlotChoice::B;
    else if(disk.choice==SlotChoice::B)r.target=SlotChoice::A;
    else if(!a_exists)r.target=SlotChoice::A;
    else if(!b_exists)r.target=SlotChoice::B;
    else return r;
    r.status=StageStatus::Ready;r.sequence=next.sequence();return r;
}
inline bool same_bytes(SlotBytes a,SlotBytes b){
    if(!a.data||!b.data||a.size!=b.size)return false;
    for(size_t i=0;i<a.size;i++)if(a.data[i]!=b.data[i])return false;
    return true;
}
}
