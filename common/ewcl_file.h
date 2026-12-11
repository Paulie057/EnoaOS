// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

namespace ewcl_file {
constexpr uint32_t INVALID=0xffffffffu, READ=0x80000000u, WRITE=0x40000000u;
constexpr unsigned MAX_HANDLES=16;
constexpr uint32_t FIRST_HANDLE=0x100;
enum Disposition : uint32_t { CreateNew=1,CreateAlways,OpenExisting,OpenAlways,TruncateExisting };
struct OpenPlan {uint32_t flags=0;bool check_exists=false;};
// Same bit values as native VFS; share=0 only, synchronous ordinary files.
inline bool plan(uint32_t access,uint32_t disposition,OpenPlan& out){
    out={};
    if(!access||(access&~(READ|WRITE)))return false;
    uint32_t f=((access&READ)?1u:0u)|((access&WRITE)?2u:0u);
    switch(disposition){
    case CreateNew: f|=4|32;break;
    case CreateAlways:f|=4|8;break;
    case OpenExisting:break;
    case OpenAlways:f|=4;break;
    case TruncateExisting:f|=8;break;
    default:return false;
    }
    if((f&(4|8))&&!(access&WRITE))return false;
    out={f,disposition==CreateAlways||disposition==OpenAlways};return true;
}
inline uint32_t error(int64_t e){
    switch(e){
    case -1:case -13:case -21:return 5;
    case -2:return 2;
    case -5:return 1117;
    case -9:return 6;
    case -14:return 998;
    case -17:return 80;
    case -20:return 3;
    case -22:return 87;
    case -24:return 4;
    case -28:return 112;
    case -30:return 19;
    default:return 1;
    }
}
// Deliberately ASCII only until the FAT driver preserves Unicode names.
// C:\ maps to the EnoaOS root. No UNC, device paths, alternate streams,
// drive-relative paths or Windows wildcard syntax.
template<class ReadChar>
bool path(ReadChar read,char* out,unsigned cap){
    if(cap<2)return false;
    uint32_t first=0,second=0;
    if(!read(0,first)||!first||!read(1,second))return false;
    unsigned i=0,n=0,component=0;
    if(second==':'){
        if(first!='C'&&first!='c')return false;
        uint32_t c=0;
        if(!read(2,c)||(c!='\\'&&c!='/'))return false;
        out[n++]='/';i=3;
    }else if(first=='\\'||first=='/'){
        if(second=='\\'||second=='/')return false;
        out[n++]='/';i=1;
    }
    for(;i<256;i++){
        uint32_t c=0;if(!read(i,c))return false;
        if(!c){
            if(!component)return false;
            if(out[n-1]==' '||out[n-1]=='.')return false;
            out[n]=0;return true;
        }
        if(c<32||c>126||c==':'||c=='*'||c=='?'||c=='"'||c=='<'||c=='>'||c=='|')return false;
        if(n+1>=cap)return false;
        if(c=='\\'||c=='/'){
            if(!component||out[n-1]==' '||out[n-1]=='.')return false;
            out[n++]='/';component=0;
        }else{
            if(++component>127)return false;
            out[n++]=char(c);
        }
    }
    return false;
}
struct Handles{
    uint32_t ids[MAX_HANDLES]{},next=FIRST_HANDLE;
    int find(uint32_t h)const{
        if(h<FIRST_HANDLE||h==INVALID)return -1;
        for(unsigned i=0;i<MAX_HANDLES;i++)if(ids[i]==h)return int(i);
        return -1;
    }
    uint32_t assign(unsigned slot){
        if(slot>=MAX_HANDLES||ids[slot]||next==INVALID)return INVALID;
        return ids[slot]=next++;
    }
    void close(unsigned slot){if(slot<MAX_HANDLES)ids[slot]=0;}
};
}
