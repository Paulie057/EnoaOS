// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

namespace hda_probe {
constexpr uint16_t BUSY=1, VALID=2;
constexpr unsigned MAX_POLLS=20, MAX_QUERIES=256;
constexpr uint32_t parameter(uint8_t codec,uint8_t node,uint8_t id){
    return (uint32_t(codec)<<28)|(uint32_t(node)<<20)|(0xf00u<<8)|id;
}
constexpr uint32_t pin_default_command(uint8_t codec,uint8_t node){
    return (uint32_t(codec)<<28)|(uint32_t(node)<<20)|(0xf1cu<<8);
}
// Read-only inventory, Intel HDA rev 1.0a sections 7.3.3/7.3.4.
struct Pin {
    unsigned device, connectivity, location, association, sequence;
    bool output, input, headphone, digital_display;
    constexpr bool analog_output_candidate() const {
        return output && !digital_display && connectivity!=1 && device<=2;
    }
};
constexpr Pin pin(uint32_t caps,uint32_t config){
    return {(config>>20)&15,(config>>30)&3,(config>>24)&63,
            (config>>4)&15,config&15,bool(caps&(1u<<4)),bool(caps&(1u<<5)),
            bool(caps&(1u<<3)),bool(caps&((1u<<7)|(1u<<24)))};
}
constexpr bool pcm48_stereo16(uint32_t widget,uint32_t rates,uint32_t formats){
    return (widget&1) && !(widget&(1u<<9)) && (rates&(1u<<6)) &&
           (rates&(1u<<17)) && (formats&1) &&
           widget!=0xffffffffu && rates!=0xffffffffu && formats!=0xffffffffu;
}
struct Nodes{unsigned first=0,count=0;};
inline bool nodes(uint32_t value,Nodes& out){
    out={};
    unsigned first=(value>>16)&255,count=value&255;
    if(first>127||count>128-first||(count&&!first))return false;
    out={first,count};return true;
}
enum class Result{Ok,Busy,Timeout,WrongCodec,Invalid};
enum class Query{Parameter,PinDefault,ConnectionList};
template<class IO>
Result execute(IO& io,uint8_t codec,uint32_t verb,uint32_t& result){
    result=0;
    if(codec>=15||(verb>>28)!=codec)return Result::Invalid;
    // Never start while an immediate command or either DMA ring is active.
    if(!io.idle()||(io.status()&BUSY))return Result::Busy;
    io.set_status(VALID); // W1C: discard stale response
    if(io.status()&(BUSY|VALID))return Result::Busy;
    io.command(verb);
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
template<class IO>
Result read(IO& io,uint8_t codec,uint8_t node,uint8_t id,uint32_t& result,Query query=Query::Parameter){
    result=0;
    if(codec>=15||node>=128)return Result::Invalid;
    uint32_t verb=parameter(codec,node,id);
    if(query==Query::PinDefault)verb=pin_default_command(codec,node);
    if(query==Query::ConnectionList)verb=(uint32_t(codec)<<28)|(uint32_t(node)<<20)|(0xf02u<<8)|id;
    return execute(io,codec,verb,result);
}
template<class IO>
Result get(IO& io,uint8_t codec,uint8_t node,uint8_t id,uint32_t& result){
    return read(io,codec,node,id,result);
}
template<class IO>
Result get_pin_default(IO& io,uint8_t codec,uint8_t node,uint32_t& result){
    return read(io,codec,node,0,result,Query::PinDefault);
}
template<class IO>
Result get_connections(IO& io,uint8_t codec,uint8_t node,uint8_t index,uint32_t& result){
    return read(io,codec,node,index,result,Query::ConnectionList);
}
}
