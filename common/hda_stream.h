// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include "hda_dma.h"

namespace hda_stream {
// SDnCTL is 24-bit; SDnSTS at +3 is W1C. Never write them as a dword.
constexpr unsigned CTL=0, TAG=2, STS=3, LPIB=4, CBL=8, LVI=12, FMT=18, BDPL=24, BDPU=28;
constexpr uint8_t RESET=1, RUN=2, BCIS=4, ERRORS=0x18, W1C=0x1c;
constexpr unsigned MAX_POLLS=20;
enum class Completion {Fetched,Fault,Timeout};
template<class IO> bool wait_ctl(IO& io,uint8_t mask,uint8_t value){
    for(unsigned i=0;i<MAX_POLLS;i++){
        uint8_t ctl=io.r8(CTL);
        if(ctl==0xff)return false;
        if((ctl&mask)==value)return true;
        io.wait();
    }
    return false;
}
template<class IO> bool stop(IO& io){
    // No interrupts enabled; clear RUN and wait for hardware acknowledgement.
    io.w8(CTL,0);
    return wait_ctl(io,RUN,0);
}
template<class IO> bool reset(IO& io){
    if(!stop(io))return false;
    io.w8(CTL,RESET);
    if(!wait_ctl(io,RESET,RESET))return false;
    io.w8(CTL,0);
    return wait_ctl(io,RESET|RUN,0);
}
template<class IO> bool prepare(IO& io,const hda_dma::Layout& l,uint64_t bdl,bool dma64,unsigned tag){
    if(tag<1||tag>15||l.entries<2||l.entries>hda_dma::MAX_BDL||
       l.cyclic_bytes<256||l.cyclic_bytes>hda_dma::MAX_BYTES||
       (l.cyclic_bytes&127)||!hda_dma::range(bdl,uint64_t(l.entries)*16,dma64))return false;
    if((io.r8(CTL)&RUN)||!reset(io))return false;
    io.w8(STS,W1C);
    io.w8(TAG,uint8_t(tag<<4));
    io.w32(CBL,l.cyclic_bytes);
    io.w16(LVI,uint16_t(l.entries-1));
    io.w16(FMT,hda_dma::FORMAT);
    io.w32(BDPL,uint32_t(bdl));
    io.w32(BDPU,uint32_t(bdl>>32));
    return !(io.r8(CTL)&(RUN|RESET))&&(io.r8(TAG)&0xf0)==(tag<<4)&&
        io.r32(CBL)==l.cyclic_bytes&&io.r16(LVI)==l.entries-1&&
        io.r16(FMT)==hda_dma::FORMAT&&io.r32(BDPL)==uint32_t(bdl)&&
        io.r32(BDPU)==uint32_t(bdl>>32)&&!(io.r8(STS)&W1C);
}
template<class IO> bool start(IO& io){
    if(io.r8(CTL)&(RESET|RUN))return false;
    io.fence(); // publish initialized BDL/PCM before enabling DMA
    io.w8(CTL,RUN);
    return wait_ctl(io,RUN,RUN);
}
template<class IO> Completion completion(IO& io,unsigned polls){
    for(unsigned i=0;i<polls;i++){
        uint8_t s=io.r8(STS),ctl=io.r8(CTL);
        if(s==0xff||ctl==0xff||(s&ERRORS)||!(ctl&RUN))return Completion::Fault;
        if(s&BCIS)return Completion::Fetched; // last descriptor reached DMA FIFO, not audible completion
        io.wait();
    }
    return Completion::Timeout;
}
}
