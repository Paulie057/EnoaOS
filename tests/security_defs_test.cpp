// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../kernel/sys/security_session_store.h"
#include "../kernel/sys/security_slots.h"
#include <cassert>
#include <cstdio>
#include <cstring>

static unsigned digit(char c){return c<='9'?unsigned(c-'0'):unsigned(c-'a'+10);}
static void hex(const char* s,uint8_t* out,size_t n){
    assert(strlen(s)==2*n);
    for(size_t i=0;i<n;i++)out[i]=uint8_t(digit(s[2*i])*16+digit(s[2*i+1]));
}
int main(){
    using namespace security_defs;
    // Independent Python cryptography Ed25519 fixture, harmless digests.
    // Test public key only; never use this key for production trust.
    uint8_t key[32],blob[HEADER+2*DIGEST+SIGNATURE],bad[sizeof blob],digest[64];
    hex("03a107bff3ce10be1d70dd18e74bc09967e4d6309ba50d5f1ddc8664125531b8",key,32);
    hex("454e4f41534947310700000000000000020000000000000044728293672287a2c58f89eba3c0d9c6264ada59611c9b6eb0a52726d9241a1e0907d0facc95a723b234f4fa155c06ee288dd060252b80507c51a9e1723ab6f1997bcdaf03ea85ed9c215c586184e857740910fb021a2c5d65d86a33ef7743eb85f4b2820fe56023aaf1623cc6bc5754d490377a2ac1ce75c2d26f994117cfd5",blob,HEADER+2*DIGEST);
    hex("f5bdae7777fc9036203978b250f1123869b2cdc6bf0744d8e9ad177b90abdc360aa80492b7c49788d997d822dd2d0c316d7d18f09b6180a730f2259d36c3bc04",blob+HEADER+2*DIGEST,SIGNATURE);
    Verified db;
    assert(verify(blob,sizeof blob,key,7,db)==Status::Valid);
    assert(db.count()==2&&db.sequence()==7);
    assert(db.contains(blob+HEADER)&&db.contains(blob+HEADER+DIGEST));
    crypto::sha512("unlisted",8,digest);
    assert(!db.contains(digest));
    uint8_t scratch[7];
    auto scan_text=[&](const char* text){
        size_t length=strlen(text),pos=0;
        return scan_verified(db,length,scratch,sizeof scratch,[&](uint8_t* p,unsigned n)->int64_t{
            size_t left=length-pos;if(n>left)n=unsigned(left);
            memcpy(p,text+pos,n);pos+=n;return n;
        },[](){});
    };
    auto match=scan_text("ENOA-SECURITY-TEST-v2\n");
    assert(match.verdict==ScanVerdict::DefinitionMatch&&match.definition_sequence==7&&match.file.bytes==22);
    assert(scan_text("ENOA-SECURITY-TEST-v1\n").verdict==ScanVerdict::TestMatch);
    assert(scan_text("unlisted").verdict==ScanVerdict::NoKnownMatch);
    assert(scan_verified(db,3,scratch,sizeof scratch,[](uint8_t*,unsigned){return -5;},[](){}).verdict==ScanVerdict::ReadError);
    assert(scan_verified(db,security_scan::MAX_SCAN+1,scratch,sizeof scratch,[](uint8_t*,unsigned){assert(false);return 0;},[](){}).verdict==ScanVerdict::TooLarge);
    assert(verify(blob,sizeof blob,key,8,db)==Status::Rollback);
    assert(db.count()==0&&!db.contains(blob+HEADER));
    assert(scan_verified(db,1,scratch,sizeof scratch,[](uint8_t*,unsigned){assert(false);return 0;},[](){}).verdict==ScanVerdict::Unavailable);
    for(size_t n=0;n<sizeof blob;n++)assert(verify(blob,n,key,0,db)==Status::Format);
    auto reset=[&](){memcpy(bad,blob,sizeof blob);};
    reset();bad[0]^=1;assert(verify(bad,sizeof bad,key,0,db)==Status::Format);
    reset();bad[20]=1;assert(verify(bad,sizeof bad,key,0,db)==Status::Format);
    reset();bad[16]=0;assert(verify(bad,sizeof bad,key,0,db)==Status::Format);
    reset();bad[17]=0xff;assert(verify(bad,sizeof bad,key,0,db)==Status::Format);
    reset();memcpy(bad+HEADER+DIGEST,bad+HEADER,DIGEST);
    assert(verify(bad,sizeof bad,key,0,db)==Status::Format);
    reset();memcpy(bad+HEADER,blob+HEADER+DIGEST,DIGEST);
    memcpy(bad+HEADER+DIGEST,blob+HEADER,DIGEST);
    assert(verify(bad,sizeof bad,key,0,db)==Status::Format);
    reset();bad[HEADER+5]^=1;
    assert(verify(bad,sizeof bad,key,0,db)==Status::Signature);
    reset();bad[8]=9;assert(verify(bad,sizeof bad,key,0,db)==Status::Signature);
    reset();bad[sizeof bad-1]^=1;assert(verify(bad,sizeof bad,key,0,db)==Status::Signature);
    // Real independent Ed25519 fixtures, sequence 7 conflict and sequence 8 update.
    uint8_t conflict[sizeof blob],newer[sizeof blob],disabled_key[32]{};
    hex("454e4f41534947310700000000000000020000000000000044728293672287a2c58f89eba3c0d9c6264ada59611c9b6eb0a52726d9241a1e0907d0facc95a723b234f4fa155c06ee288dd060252b80507c51a9e1723ab6f1511cacefbefecd358bb1e373f3b63263be1514fe03c4232ff216a73f733fc1b6a1dd802a413fa6dee6c26de1d21d6c0a1225757c0b0abf004f8eeb5c09e831ae0388c92639b06fd5a53c42c9490bd64325b858b4f70dbf4a269752cbc89b01323cb692c8b535e9dbbc0cf37738770bb9b38a3163d620cd22cd54c46bfcd93907",conflict,sizeof conflict);
    hex("454e4f41534947310800000000000000020000000000000044728293672287a2c58f89eba3c0d9c6264ada59611c9b6eb0a52726d9241a1e0907d0facc95a723b234f4fa155c06ee288dd060252b80507c51a9e1723ab6f1511cacefbefecd358bb1e373f3b63263be1514fe03c4232ff216a73f733fc1b6a1dd802a413fa6dee6c26de1d21d6c0a1225757c0b0abf004f8eeb5c09e831ae5dc21ab7023b85204343fed0b107908c8e0b84d74ca1e18b323541a0a6a2f9a682a68e152b905242779925e41fa203c9ea2ab64db85b86f520355bf7a3097807",newer,sizeof newer);
    SlotBytes a{blob,sizeof blob},b{newer,sizeof newer},c{conflict,sizeof conflict},broken{bad,sizeof bad};
    assert(select_slots(a,b,key,0).choice==SlotChoice::B);
    assert(select_slots(b,a,key,0).choice==SlotChoice::A);
    assert(select_slots(a,a,key,7).choice==SlotChoice::A);
    assert(select_slots(a,c,key,0).choice==SlotChoice::Conflict);
    assert(select_slots(a,broken,key,0).choice==SlotChoice::A);
    assert(select_slots(broken,b,key,0).choice==SlotChoice::B);
    assert(select_slots({},b,key,8).sequence==8);
    assert(select_slots(a,broken,key,8).choice==SlotChoice::None);
    assert(select_slots(a,b,key,9).choice==SlotChoice::None);
    assert(select_slots({},broken,key,0).choice==SlotChoice::None);
    assert(select_slots({blob,sizeof blob-1},b,key,0).choice==SlotChoice::B);
    // Staging must never select the newest valid disk slot for overwrite.
    assert(plan_stage(a,{},false,{},false,key,0).target==SlotChoice::A);
    assert(plan_stage(b,a,true,{},false,key,7).target==SlotChoice::B);
    assert(plan_stage(b,{},false,a,true,key,7).target==SlotChoice::A);
    assert(plan_stage(b,a,true,broken,true,key,7).target==SlotChoice::B);
    assert(plan_stage(b,broken,true,a,true,key,7).target==SlotChoice::A);
    assert(plan_stage(a,b,true,{},false,key,0).status==StageStatus::Rollback);
    assert(plan_stage(a,{},false,{},false,key,7).status==StageStatus::Rollback);
    assert(plan_stage(b,a,true,c,true,key,0).status==StageStatus::Conflict);
    assert(plan_stage(b,broken,true,broken,true,key,0).status==StageStatus::NoSafeSlot);
    assert(plan_stage(b,broken,true,{},false,key,0).target==SlotChoice::B);
    assert(plan_stage(broken,a,true,{},false,key,0).status==StageStatus::InvalidSignature);
    assert(plan_stage({},a,true,{},false,key,0).status==StageStatus::InvalidFormat);
    assert(same_bytes(a,a)&&!same_bytes(a,b)&&!same_bytes(a,{blob,sizeof blob-1})&&!same_bytes({},{}));
    SessionStore disabled(disabled_key);
    assert(!disabled.enabled()&&disabled.install(blob,sizeof blob)==InstallStatus::Disabled);
    SessionStore store(key);
    assert(store.enabled()&&store.count()==0);
    assert(store.scan(1,scratch,sizeof scratch,[](uint8_t*,unsigned){assert(false);return 0;},[](){}).verdict==ScanVerdict::Unavailable);
    assert(store.install(blob,sizeof blob)==InstallStatus::Installed);
    assert(store.sequence()==7&&store.count()==2);
    assert(store.install(blob,sizeof blob)==InstallStatus::Unchanged);
    assert(store.install(conflict,sizeof conflict)==InstallStatus::Conflict);
    assert(store.install(bad,sizeof bad)==InstallStatus::Signature);
    assert(store.sequence()==7&&store.contains(blob+HEADER+DIGEST));
    assert(store.install(newer,sizeof newer)==InstallStatus::Installed);
    assert(store.sequence()==8&&store.contains(newer+HEADER+DIGEST));
    assert(!store.contains(blob+HEADER+DIGEST));
    assert(store.install(blob,sizeof blob)==InstallStatus::Rollback);
    memcpy(digest,newer+HEADER+DIGEST,64);memset(newer,0,sizeof newer);
    assert(store.contains(digest)&&store.sequence()==8);
    key[0]^=1;assert(verify(blob,sizeof blob,key,0,db)==Status::Signature);
    assert(db.count()==0);
    puts("PASS: authenticated bounded Security definition format, lookup, tampering and rollback floor");
}
