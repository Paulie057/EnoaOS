// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../kernel/sys/security_scan.h"
#include <cassert>
#include <cstdio>
#include <cstring>
int main(){
    using namespace security_scan;
    const char fixture[]="ENOA-SECURITY-TEST-v1\n";
    uint8_t scratch[7];
    uint64_t pos=0;unsigned yields=0;
    auto read=[&](uint8_t* dst,unsigned n)->int64_t{
        unsigned left=sizeof(fixture)-1-pos;
        if(n>left)n=left;
        if(n>3)n=3;
        memcpy(dst,fixture+pos,n);pos+=n;return n;
    };
    auto r=scan(sizeof(fixture)-1,scratch,sizeof scratch,read,[&](){++yields;});
    assert(r.verdict==Verdict::TestMatch&&r.bytes==22&&yields>1&&equal_digest(r.digest,TEST_DIGEST));
    pos=0;r=scan(21,scratch,sizeof scratch,read,[](){});
    assert(r.verdict==Verdict::ReadError);
    pos=0;r=scan(23,scratch,sizeof scratch,read,[](){});
    assert(r.verdict==Verdict::ReadError);
    r=scan(8,scratch,sizeof scratch,[](uint8_t*,unsigned){return -5;},[](){});
    assert(r.verdict==Verdict::ReadError);
    r=scan(MAX_SCAN+1,scratch,sizeof scratch,[](uint8_t*,unsigned){assert(false);return 0;},[](){});
    assert(r.verdict==Verdict::TooLarge);
    r=scan(0,scratch,sizeof scratch,[](uint8_t*,unsigned){return 0;},[](){});
    assert(r.verdict==Verdict::NoKnownMatch&&r.bytes==0);
    uint8_t digest[64];crypto::sha512("ENOA-SECURITY-TEST-v2\n",22,digest);
    assert(classify(digest)==Verdict::NoKnownMatch);
    std::puts("PASS: Enoa Security streaming SHA-512, harmless signature, short reads and errors");
}
