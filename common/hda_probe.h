// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

namespace hda_probe {
constexpr uint16_t BUSY=1, VALID=2;
constexpr unsigned MAX_POLLS=20, MAX_QUERIES=96;
constexpr uint32_t parameter(uint8_t codec,uint8_t node,uint8_t id){
    return (uint32_t(codec)<<28)|(uint32_t(node)<<20)|(0xf00u<<8)|id;
}
struct Nodes{unsigned first=0,count=0;};
inline bool nodes(uint32_t value,Nodes& out){
    out={};
    unsigned first=(value>>16)&255,count=value&255;
    if(first>127||count>128-first||(count&&!first))return false;
    out={first,count};return true;
}
enum class Result{Ok,Busy,Timeout,WrongCodec,Invalid};
template<class IO>
Result get(IO& io,uint8_t codec,uint8_t node,uint8_t id,uint32_t& result){
    result=0;
    if(codec>=15||node>=128)return Result::Invalid;
    // Never start while an immediate command or either DMA ring is active.
    if(!io.idle()||(io.status()&BUSY))return Result::Busy;
    io.set_status(VALID); // W1C: discard stale response
    if(io.status()&(BUSY|VALID))return Result::Busy;
    io.command(parameter(codec,node,id));
    io.set_status(BUSY);
    for(unsigned i=0;i<MAX_POLLS;i++){
        uint16_t status=io.status();
        if(!(status&BUSY)&&(status&VALID)){
            if(((status>>4)&15)!=codec){io.set_status(VALID);return Result::WrongCodec;}
            result=io.response();
            io.set_status(VALID);
            return Result::Ok;
        }
        io.wait();
    }
    return Result::Timeout;
}
}
