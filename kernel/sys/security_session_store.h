// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include "security_defs.h"

namespace security_defs {
enum class InstallStatus { Installed, Unchanged, Disabled, Format, Signature, Rollback, Conflict };

// Single-owner store: all access is serialized by the shell. Do not expose
// its internal Verified view or call install from a scan callback. The
// runtime key is copied once at construction, not supplied by an update.
class SessionStore {
public:
    constexpr explicit SessionStore(const uint8_t (&key)[32]){
        for(unsigned i=0;i<32;i++){key_[i]=key[i];enabled_|=key[i]!=0;}
    }
    SessionStore(const SessionStore&)=delete;
    SessionStore& operator=(const SessionStore&)=delete;
    bool enabled() const{return enabled_;}
    uint64_t sequence() const{return active_.sequence();}
    uint32_t count() const{return active_.count();}
    InstallStatus install(const uint8_t* bytes,size_t size){
        if(!enabled_)return InstallStatus::Disabled;
        // Caller owns the private stable candidate buffer throughout this call.
        Verified candidate;
        switch(verify(bytes,size,key_,sequence(),candidate)){
        case Status::Format:return InstallStatus::Format;
        case Status::Signature:return InstallStatus::Signature;
        case Status::Rollback:return InstallStatus::Rollback;
        case Status::Valid:break;
        }
        size_t length=size_t(candidate.count())*DIGEST;
        if(candidate.sequence()==sequence()){
            if(candidate.count()!=count())return InstallStatus::Conflict;
            for(size_t i=0;i<length;i++)
                if(entries_[i]!=bytes[HEADER+i])return InstallStatus::Conflict;
            return InstallStatus::Unchanged;
        }
        // No fallible operation remains: copy only authenticated entries
        // and publish the new metadata. Prior state survives any rejection.
        for(size_t i=0;i<length;i++)entries_[i]=bytes[HEADER+i];
        active_.entries_=entries_;
        active_.count_=candidate.count();
        active_.sequence_=candidate.sequence();
        return InstallStatus::Installed;
    }
    bool contains(const uint8_t digest[DIGEST]) const{return active_.contains(digest);}
    template<class Read,class Yield>
    ScanResult scan(uint64_t expected,uint8_t* scratch,unsigned capacity,Read read,Yield yield) const{
        return scan_verified(active_,expected,scratch,capacity,read,yield);
    }
private:
    uint8_t key_[32]{};
    bool enabled_=false;
    Verified active_{};
    uint8_t entries_[MAX_ENTRIES*DIGEST]{};
};
}
