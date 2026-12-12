// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../common/hda_probe.h"
#include "../common/hda_topology.h"
#include "../common/hda_dma.h"
#include "../common/hda_stream.h"
#include <cassert>
#include <cstdio>

struct Fake{
    uint16_t reg=2;
    uint32_t verb=0,value=0x12345678;
    bool rings=false,reply=true,wrong=false,stale_stuck=false;
    unsigned writes=0,waits=0;
    bool idle(){return !rings;}
    uint16_t status(){return reg;}
    void set_status(uint16_t v){
        if(v==2){if(!stale_stuck)reg&=~2u;}
        else if(v==1){reg=1;++writes;}
    }
    void command(uint32_t v){verb=v;}
    uint32_t response(){return value;}
    void wait(){++waits;if(reply)reg=2|((wrong?3:verb>>28)<<4);}
};
struct FakeStream {
    uint8_t bytes[32]{};
    bool stuck_run=false,stuck_reset=false,ignore_format=false,reply=true,fault=false,published=false;
    unsigned waits=0;
    uint8_t r8(unsigned off){return bytes[off];}
    uint16_t r16(unsigned off){return uint16_t(bytes[off])|(uint16_t(bytes[off+1])<<8);}
    uint32_t r32(unsigned off){return uint32_t(r16(off))|(uint32_t(r16(off+2))<<16);}
    void w8(unsigned off,uint8_t v){
        using namespace hda_stream;
        if(off==STS){bytes[off]&=~v;return;}
        if(off==CTL){
            if(stuck_reset&&(v&RESET))return;
            if(stuck_run&&(bytes[off]&RUN)&&!(v&RUN))return;
            if(v&RUN)assert(published);
        }
        bytes[off]=v;
    }
    void w16(unsigned off,uint16_t v){
        if(ignore_format&&off==hda_stream::FMT)return;
        bytes[off]=uint8_t(v);bytes[off+1]=uint8_t(v>>8);
    }
    void w32(unsigned off,uint32_t v){w16(off,uint16_t(v));w16(off+2,uint16_t(v>>16));}
    void wait(){
        ++waits;
        if(bytes[hda_stream::CTL]&hda_stream::RUN){
            if(fault)bytes[hda_stream::STS]|=0x10;
            else if(reply)bytes[hda_stream::STS]|=hda_stream::BCIS;
        }
    }
    void fence(){published=true;}
};
int main(){
    using namespace hda_probe;
    assert(parameter(2,5,9)==0x205f0009u);
    Nodes n;
    assert(nodes(0x00010003,n)&&n.first==1&&n.count==3);
    assert(nodes(0,n)&&!n.count);
    assert(!nodes(0x007f0002,n)&&!nodes(0x00000001,n)&&!nodes(0x00ff0001,n));
    Fake good;uint32_t value=0;
    assert(get(good,2,5,9,value)==Result::Ok&&value==good.value&&good.writes==1);
    assert(good.verb==parameter(2,5,9)&&!(good.reg&VALID));
    Fake busy;busy.reg=1;
    assert(get(busy,0,0,0,value)==Result::Busy&&!busy.writes);
    Fake dma;dma.rings=true;
    assert(get(dma,0,0,0,value)==Result::Busy&&!dma.writes);
    Fake stale;stale.stale_stuck=true;
    assert(get(stale,0,0,0,value)==Result::Busy&&!stale.writes);
    Fake timeout;timeout.reply=false;
    assert(get(timeout,0,0,0,value)==Result::Timeout&&timeout.waits==MAX_POLLS);
    Fake wrong;wrong.wrong=true;
    assert(get(wrong,2,0,0,value)==Result::WrongCodec&&value==0);
    Fake invalid;
    assert(get(invalid,15,0,0,value)==Result::Invalid&&!invalid.writes);
    assert(get(invalid,0,128,0,value)==Result::Invalid&&!invalid.writes);
    assert(pin_default_command(2,5)==0x205f1c00u);
    Fake config;
    assert(get_pin_default(config,2,5,value)==Result::Ok);
    assert(config.verb==pin_default_command(2,5));
    Fake invalid_pin;
    assert(get_pin_default(invalid_pin,15,5,value)==Result::Invalid&&!invalid_pin.writes);
    auto speaker=pin(1u<<4,0x90100021u);
    assert(speaker.device==1&&speaker.connectivity==2&&speaker.location==16);
    assert(speaker.association==2&&speaker.sequence==1&&speaker.analog_output_candidate());
    auto headphones=pin((1u<<4)|(1u<<3),0x02200010u);
    assert(headphones.headphone&&headphones.analog_output_candidate());
    assert(!pin(1u<<4,0x40000000u).analog_output_candidate()); // disconnected
    assert(!pin(1u<<5,0).analog_output_candidate()); // input only
    assert(!pin((1u<<4)|(1u<<7),0).analog_output_candidate()); // HDMI
    assert(!pin((1u<<4)|(1u<<24),0).analog_output_candidate()); // DP
    assert(!pin(1u<<4,0x00400000u).analog_output_candidate()); // SPDIF role
    constexpr uint32_t pcm=(1u<<17)|(1u<<6);
    assert(pcm48_stereo16(1,pcm,1));
    assert(!pcm48_stereo16(0,pcm,1)); // mono
    assert(!pcm48_stereo16(1|(1u<<9),pcm,1)); // digital
    assert(!pcm48_stereo16(1,1u<<17,1)); // missing rate
    assert(!pcm48_stereo16(1,1u<<6,1)); // missing bit depth
    assert(!pcm48_stereo16(1,pcm,2)); // no PCM
    assert(!pcm48_stereo16(1,0xffffffffu,1));
    Fake connections;
    assert(get_connections(connections,2,5,4,value)==Result::Ok);
    assert(connections.verb==0x205f0204u);
    using namespace hda_topology;
    Connections links;
    auto short_list=[](unsigned i,uint32_t& word){assert(i==0);word=0x00008603;return true;};
    assert(decode(2,2,10,short_list,links));
    assert(links.count==4&&links.node[0]==3&&links.node[3]==6);
    auto long_list=[](unsigned i,uint32_t& word){assert(i==0);word=0x80060003;return true;};
    assert(decode(0x82,2,10,long_list,links)&&links.count==4);
    auto bad_range=[](unsigned,uint32_t& word){word=0x85;return true;};
    assert(!decode(1,2,10,bad_range,links));
    auto bad_nid=[](unsigned,uint32_t& word){word=0x0080;return true;};
    assert(!decode(0x81,2,10,bad_nid,links));
    auto descending=[](unsigned,uint32_t& word){word=0x8506;return true;};
    assert(!decode(2,2,10,descending,links));
    auto failed=[](unsigned,uint32_t&){return false;};
    assert(!decode(1,2,10,failed,links));
    Graph graph;
    graph.kind[2]=Kind::Converter;
    graph.kind[3]=Kind::Mixer;
    graph.kind[4]=Kind::Selector;
    graph.kind[5]=Kind::Pin;
    graph.kind[6]=Kind::Pin;
    Connections l;
    assert(l.append(3,false,2,10));graph.connect(5,l);
    l.count=0;assert(l.append(4,false,2,10));graph.connect(3,l);
    l.count=0;assert(l.append(3,false,2,10));graph.connect(4,l);
    uint8_t converter=0;unsigned hops=0;
    assert(!graph.route(5,converter,hops)); // cycle without converter
    assert(l.append(2,false,2,10));graph.connect(4,l);
    assert(graph.route(5,converter,hops)&&converter==2&&hops==3);
    Route route;
    assert(graph.plan(5,route)&&route.count==4);
    assert(route.node[0]==5&&route.node[1]==3&&route.node[2]==4&&route.node[3]==2);
    assert(route.input_index[0]==0&&route.input_index[1]==0&&route.input_index[2]==1);
    // Replace, rather than union, connection lists.
    l.count=0;assert(l.append(3,false,2,10));graph.connect(4,l);
    assert(!graph.plan(5,route)&&route.count==0);
    // The first occurrence of a repeated target provides its selector index.
    assert(l.append(2,false,2,10));assert(l.append(2,false,2,10));graph.connect(4,l);
    assert(graph.plan(5,route)&&route.input_index[2]==1);
    l.count=0;assert(l.append(5,false,2,10));graph.connect(6,l);
    assert(!graph.route(6,converter,hops)); // never traverse another pin
    assert(!graph.route(128,converter,hops));
    hda_dma::Descriptor bdl[hda_dma::MAX_BDL]{};
    hda_dma::Layout dma_layout;
    using hda_dma::build;
    assert(build(4,0x10000,256,0x20000,false,bdl,256,dma_layout));
    assert(dma_layout.entries==2&&dma_layout.cyclic_bytes==256&&dma_layout.padding_bytes==252);
    assert(bdl[0].address==0x10000&&bdl[0].bytes==128&&bdl[1].address==0x10080&&bdl[1].bytes==128);
    assert(build(8196,0x10000,8320,0x20000,false,bdl,256,dma_layout));
    assert(bdl[0].bytes==8192&&bdl[1].bytes==128&&dma_layout.padding_bytes==124);
    assert(build(hda_dma::MAX_BYTES,0x100000000ULL,hda_dma::MAX_BYTES,0x20000,true,bdl,256,dma_layout));
    uint32_t sum=0;
    for(unsigned i=0;i<dma_layout.entries;i++){
        assert(bdl[i].bytes&&!(bdl[i].bytes&127)&&!(bdl[i].address&127)&&bdl[i].flags==0);
        sum+=bdl[i].bytes;
    }
    assert(sum==dma_layout.cyclic_bytes&&sum==hda_dma::MAX_BYTES);
    assert(!build(4,0x100000000ULL,256,0x20000,false,bdl,256,dma_layout));
    assert(!build(4,0xffffff80ULL,256,0x20000,false,bdl,256,dma_layout));
    assert(!build(4,0x10001,256,0x20000,false,bdl,256,dma_layout));
    assert(!build(4,0x10000,255,0x20000,false,bdl,256,dma_layout));
    assert(!build(4,0x10000,256,0x10080,false,bdl,256,dma_layout));
    assert(!build(4,0x10000,256,0x20000,false,bdl,1,dma_layout));
    assert(!build(3,0x10000,256,0x20000,false,bdl,256,dma_layout));
    assert(!build(hda_dma::MAX_BYTES+4,0x10000,256,0x20000,false,bdl,256,dma_layout));
    assert(!dma_layout.entries);
    hda_dma::Layout stream_layout;
    assert(hda_dma::layout(8196,stream_layout));
    FakeStream stream;
    stream.bytes[hda_stream::STS]=hda_stream::W1C;
    assert(hda_stream::prepare(stream,stream_layout,0x20000,false,1));
    assert(stream.r16(hda_stream::FMT)==0x11&&stream.r32(hda_stream::CBL)==8320);
    assert(stream.r16(hda_stream::LVI)==1&&stream.r8(hda_stream::TAG)==0x10);
    assert(!stream.r8(hda_stream::STS));
    assert(hda_stream::start(stream)&&stream.published);
    assert(hda_stream::completion(stream,3)==hda_stream::Completion::Fetched);
    assert(hda_stream::stop(stream)&&!(stream.r8(hda_stream::CTL)&hda_stream::RUN));
    FakeStream active;active.bytes[hda_stream::CTL]=hda_stream::RUN;
    assert(!hda_stream::prepare(active,stream_layout,0x20000,false,1));
    assert(active.r8(hda_stream::CTL)==hda_stream::RUN);
    FakeStream bad_reset;bad_reset.stuck_reset=true;
    assert(!hda_stream::prepare(bad_reset,stream_layout,0x20000,false,1));
    FakeStream bad_readback;bad_readback.ignore_format=true;
    assert(!hda_stream::prepare(bad_readback,stream_layout,0x20000,false,1));
    FakeStream fault;fault.fault=true;
    assert(hda_stream::prepare(fault,stream_layout,0x20000,false,1)&&hda_stream::start(fault));
    assert(hda_stream::completion(fault,3)==hda_stream::Completion::Fault);
    fault.stuck_run=true;
    assert(!hda_stream::stop(fault));
    FakeStream no_reply;no_reply.reply=false;
    assert(hda_stream::prepare(no_reply,stream_layout,0x20000,false,1)&&hda_stream::start(no_reply));
    assert(hda_stream::completion(no_reply,3)==hda_stream::Completion::Timeout);
    assert(hda_stream::stop(no_reply));
    assert(!hda_stream::prepare(no_reply,stream_layout,0x20001,false,1));
    assert(!hda_stream::prepare(no_reply,stream_layout,0x20000,false,0));
    puts("PASS: HDA commands, analog routes, DMA staging and bounded stream lifecycle");
}
