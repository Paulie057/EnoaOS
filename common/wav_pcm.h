// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

namespace wav {
constexpr unsigned RATE=48000, MAX_SECONDS=8;
constexpr uint64_t MAX_FILE=RATE*4ull*MAX_SECONDS+4096;
struct Pcm { const uint8_t* samples=nullptr; uint32_t bytes=0,rate=0;uint16_t channels=0; };
inline uint32_t le(const uint8_t* p,unsigned n){
    uint32_t v=0;for(unsigned i=0;i<n;i++)v|=uint32_t(p[i])<<(8*i);return v;
}
inline bool tag(const uint8_t* p,const char* s){return p[0]==s[0]&&p[1]==s[1]&&p[2]==s[2]&&p[3]==s[3];}
inline bool parse(const uint8_t* p,uint64_t size,Pcm& out){
    out={};Pcm candidate{};
    if(!p||size<12||size>MAX_FILE||!tag(p,"RIFF")||!tag(p+8,"WAVE"))return false;
    uint64_t end=uint64_t(le(p+4,4))+8;
    if(end<12||end>size)return false;
    bool fmt=false,data=false;
    for(uint64_t at=12;at<end;){
        if(end-at<8)return false;
        uint32_t n=le(p+at+4,4);
        uint64_t step=8ull+n+(n&1);
        if(step>end-at)return false;
        auto* chunk=p+at+8;
        if(tag(p+at,"fmt ")){
            if(fmt||n<16||le(chunk,2)!=1||le(chunk+14,2)!=16)return false;
            candidate.channels=le(chunk+2,2);
            candidate.rate=le(chunk+4,4);
            if((candidate.channels!=1&&candidate.channels!=2)||candidate.rate!=RATE||
               le(chunk+12,2)!=candidate.channels*2u||
               le(chunk+8,4)!=candidate.rate*candidate.channels*2u)return false;
            fmt=true;
        }else if(tag(p+at,"data")){
            if(data||!n)return false;
            candidate.samples=chunk;candidate.bytes=n;data=true;
        }
        at+=step;
    }
    if(!fmt||!data||candidate.bytes%(candidate.channels*2u)||
       candidate.bytes>RATE*MAX_SECONDS*candidate.channels*2u)return false;
    out=candidate;return true;
}
inline uint32_t frames(const Pcm& p){return p.channels?p.bytes/(p.channels*2u):0;}
inline void stereo(const Pcm& p,uint8_t* out){
    for(uint32_t i=0;i<frames(p);i++){
        const auto* src=p.samples+i*p.channels*2u;
        out[4*i]=src[0];out[4*i+1]=src[1];
        out[4*i+2]=src[p.channels==2?2:0];out[4*i+3]=src[p.channels==2?3:1];
    }
}
}
