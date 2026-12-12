// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../common/hda_probe.h"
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
    puts("PASS: HDA bounded commands, pin configuration and PCM capability decoding");
}
