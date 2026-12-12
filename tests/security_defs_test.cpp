// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../kernel/sys/security_defs.h"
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
    hex("454e4f41534947310700000000000000020000000000000038513a5e37291623e0315cbf0b653576b8f8e639046aeab33149e12bbb612d5bff4dcc9e3d0b57ccdfd0acafe45ed4d4ae9727e7fb4ef5e74992bd01825ea8565a04d04a142491d5595e1bbda283b29b7fe524e1462b37eb012df8688f3fdd14f177a1ef555bc5b6f31510c4e19cd2ec4b57f763c210f0ec8aa70429c111d0d1",blob,HEADER+2*DIGEST);
    hex("5366b0e1d753a734d19f343bbd3de91d01722c899a6dcd23cbe4b82e5ed7d96585e0452715997515c6417d355309c57fc8e69644ba35f4720bbfada9a01ad10f",blob+HEADER+2*DIGEST,SIGNATURE);
    Verified db;
    assert(verify(blob,sizeof blob,key,7,db)==Status::Valid);
    assert(db.count()==2&&db.sequence()==7);
    assert(db.contains(blob+HEADER)&&db.contains(blob+HEADER+DIGEST));
    crypto::sha512("unlisted",8,digest);
    assert(!db.contains(digest));
    assert(verify(blob,sizeof blob,key,8,db)==Status::Rollback);
    assert(db.count()==0&&!db.contains(blob+HEADER));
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
    key[0]^=1;assert(verify(blob,sizeof blob,key,0,db)==Status::Signature);
    assert(db.count()==0);
    puts("PASS: authenticated bounded Security definition format, lookup, tampering and rollback floor");
}
