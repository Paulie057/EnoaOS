// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include "../lib/ed25519.h"

namespace security_scan {
// Harmless exact-match fixture; not a malware database.
constexpr uint8_t TEST_DIGEST[64]={
    0x99,0x7b,0xcd,0xaf,0x03,0xea,0x85,0xed,0x9c,0x21,0x5c,0x58,0x61,0x84,0xe8,0x57,
    0x74,0x09,0x10,0xfb,0x02,0x1a,0x2c,0x5d,0x65,0xd8,0x6a,0x33,0xef,0x77,0x43,0xeb,
    0x85,0xf4,0xb2,0x82,0x0f,0xe5,0x60,0x23,0xaa,0xf1,0x62,0x3c,0xc6,0xbc,0x57,0x54,
    0xd4,0x90,0x37,0x7a,0x2a,0xc1,0xce,0x75,0xc2,0xd2,0x6f,0x99,0x41,0x17,0xcf,0xd5
};
constexpr uint64_t MAX_SCAN=128ull*1024*1024;
enum class Verdict { NoKnownMatch, TestMatch, ReadError, TooLarge };
struct Result { Verdict verdict=Verdict::ReadError; uint64_t bytes=0;uint8_t digest[64]{}; };
inline bool equal_digest(const uint8_t* a,const uint8_t* b){
    unsigned diff=0;for(unsigned i=0;i<64;i++)diff|=a[i]^b[i];return !diff;
}
inline Verdict classify(const uint8_t* digest){
    return equal_digest(digest,TEST_DIGEST)?Verdict::TestMatch:Verdict::NoKnownMatch;
}
// Reader returns bytes read, zero at EOF or negative on error.
// A short read is allowed, but EOF must agree with the snapshotted length.
// The caller provides a bounded scratch buffer and optional cooperative yield.
template<class Read,class Yield>
Result scan(uint64_t expected,uint8_t* scratch,unsigned capacity,Read read,Yield yield){
    Result r;
    if(expected>MAX_SCAN){r.verdict=Verdict::TooLarge;return r;}
    if(!scratch||!capacity||capacity>65536)return r;
    crypto::Sha512 hash;
    while(r.bytes<expected){
        unsigned want=expected-r.bytes<capacity?unsigned(expected-r.bytes):capacity;
        int64_t n=read(scratch,want);
        if(n<=0||uint64_t(n)>want)return r;
        hash.update(scratch,size_t(n));r.bytes+=uint64_t(n);
        yield();
    }
    if(read(scratch,1)!=0)return r;
    hash.final(r.digest);
    r.verdict=classify(r.digest);return r;
}
}
