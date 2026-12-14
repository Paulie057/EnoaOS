// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include "security_scan.h"

namespace security_defs {
// ENOASIG1: magic[8], sequence LE64, count LE32, reserved LE32 (zero),
// sorted unique SHA-512 digests[count][64], Ed25519 signature[64].
// The signature covers every preceding byte, including magic and sequence.
constexpr size_t HEADER=24, DIGEST=64, SIGNATURE=64;
constexpr uint32_t MAX_ENTRIES=4096;
constexpr size_t MAX_BYTES=HEADER+MAX_ENTRIES*DIGEST+SIGNATURE;
enum class Status { Valid, Format, Signature, Rollback };

inline uint64_t le(const uint8_t* p,unsigned n){
    uint64_t value=0;for(unsigned i=0;i<n;i++)value|=uint64_t(p[i])<<(8*i);
    return value;
}
inline int compare(const uint8_t* a,const uint8_t* b){
    for(unsigned i=0;i<DIGEST;i++){if(a[i]<b[i])return -1;if(a[i]>b[i])return 1;}
    return 0;
}
// View borrows caller-owned immutable bytes. Never publish a view over a
// writable file mapping or release its backing allocation while in use.
class Verified {
public:
    uint64_t sequence() const{return sequence_;}
    uint32_t count() const{return count_;}
    bool contains(const uint8_t digest[DIGEST]) const{
        if(!entries_||!digest)return false;
        uint32_t lo=0,hi=count_;
        while(lo<hi){
            uint32_t mid=lo+(hi-lo)/2;
            int order=compare(entries_+size_t(mid)*DIGEST,digest);
            if(!order)return true;
            if(order<0)lo=mid+1;else hi=mid;
        }
        return false;
    }
private:
    const uint8_t* entries_=nullptr;
    uint64_t sequence_=0;
    uint32_t count_=0;
    friend class SessionStore;
    friend Status verify(const uint8_t*,size_t,const uint8_t*,uint64_t,Verified&);
};
// Trust key and minimum sequence are supplied by a trusted caller, not by
// the database. No persistent rollback state or runtime key is installed.
inline Status verify(const uint8_t* data,size_t n,const uint8_t* public_key,
                     uint64_t minimum_sequence,Verified& out){
    out=Verified{};
    if(!data||!public_key||n<HEADER+SIGNATURE||n>MAX_BYTES)return Status::Format;
    constexpr uint8_t magic[]={'E','N','O','A','S','I','G','1'};
    for(unsigned i=0;i<8;i++)if(data[i]!=magic[i])return Status::Format;
    uint64_t seq=le(data+8,8);
    uint32_t count=uint32_t(le(data+16,4));
    if(!seq||!count||count>MAX_ENTRIES||le(data+20,4)||
       n!=HEADER+size_t(count)*DIGEST+SIGNATURE)return Status::Format;
    const auto* entries=data+HEADER;
    for(uint32_t i=1;i<count;i++)
        if(compare(entries+size_t(i-1)*DIGEST,entries+size_t(i)*DIGEST)>=0)return Status::Format;
    if(!crypto::ed25519_verify(data+n-SIGNATURE,data,n-SIGNATURE,public_key))return Status::Signature;
    if(seq<minimum_sequence)return Status::Rollback;
    out.entries_=entries;out.count_=count;out.sequence_=seq;
    return Status::Valid;
}

// Separate verdicts keep an absent database or a read failure from looking
// like a clean scan. This adapter does not install a runtime database.
enum class ScanVerdict { Unavailable, ReadError, TooLarge, TestMatch, DefinitionMatch, NoKnownMatch };
struct ScanResult {
    ScanVerdict verdict=ScanVerdict::Unavailable;
    security_scan::Result file{};
    uint64_t definition_sequence=0;
};
template<class Read,class Yield>
ScanResult scan_verified(const Verified& db,uint64_t expected,uint8_t* scratch,unsigned capacity,Read read,Yield yield){
    ScanResult out;
    if(!db.count())return out;
    out.definition_sequence=db.sequence();
    out.file=security_scan::scan(expected,scratch,capacity,read,yield);
    switch(out.file.verdict){
    case security_scan::Verdict::ReadError:out.verdict=ScanVerdict::ReadError;break;
    case security_scan::Verdict::TooLarge:out.verdict=ScanVerdict::TooLarge;break;
    case security_scan::Verdict::TestMatch:out.verdict=ScanVerdict::TestMatch;break;
    case security_scan::Verdict::NoKnownMatch:
        out.verdict=db.contains(out.file.digest)?ScanVerdict::DefinitionMatch:ScanVerdict::NoKnownMatch;break;
    }
    return out;
}
}
