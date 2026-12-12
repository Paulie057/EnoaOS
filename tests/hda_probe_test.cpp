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
    puts("PASS: HDA bounded immediate commands, response identity and node ranges");
}
