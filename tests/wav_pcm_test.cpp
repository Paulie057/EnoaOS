// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../common/wav_pcm.h"
#include <cassert>
#include <cstdio>
#include <cstring>

static void put(uint8_t* b,uint32_t v,unsigned n){for(unsigned i=0;i<n;i++)b[i]=uint8_t(v>>(8*i));}
static void fixture(uint8_t* b){
    memset(b,0,48);memcpy(b,"RIFF",4);put(b+4,40,4);memcpy(b+8,"WAVEfmt ",8);
    put(b+16,16,4);put(b+20,1,2);put(b+22,1,2);put(b+24,48000,4);
    put(b+28,96000,4);put(b+32,2,2);put(b+34,16,2);
    memcpy(b+36,"data",4);put(b+40,4,4);b[44]=0x34;b[45]=0x12;b[46]=0xfe;b[47]=0xff;
}
int main(){
    uint8_t b[48],out[8];wav::Pcm p;
    fixture(b);assert(wav::parse(b,sizeof b,p)&&wav::frames(p)==2&&p.channels==1);
    wav::stereo(p,out);
    assert(!memcmp(out,"\x34\x12\x34\x12\xfe\xff\xfe\xff",8));
    for(unsigned n=0;n<48;n++)assert(!wav::parse(b,n,p));
    fixture(b);put(b+20,3,2);assert(!wav::parse(b,sizeof b,p));
    fixture(b);put(b+24,44100,4);assert(!wav::parse(b,sizeof b,p));
    fixture(b);put(b+34,8,2);assert(!wav::parse(b,sizeof b,p));
    fixture(b);put(b+40,0xffffffff,4);assert(!wav::parse(b,sizeof b,p));
    fixture(b);put(b+4,0xffffffff,4);assert(!wav::parse(b,sizeof b,p));
    fixture(b);put(b+40,3,4);assert(!wav::parse(b,sizeof b,p));
    fixture(b);put(b+22,2,2);put(b+28,192000,4);put(b+32,4,2);
    assert(wav::parse(b,sizeof b,p)&&wav::frames(p)==1);
    wav::stereo(p,out);assert(!memcmp(out,b+44,4));
    std::puts("PASS: bounded PCM WAV parsing and stereo conversion");
}
