// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

namespace pci_caps {
enum class State {Absent,Valid,Malformed,Unsupported};
struct Info {
    State state=State::Absent;
    uint8_t count=0, pm=0, msi=0, msix=0, express=0;
    uint8_t version=0,type=0,speed=0,width=0,max_speed=0,max_width=0;
    bool link_known=false;
};
inline bool link_type(unsigned t){
    return t==0||t==1||(t>=4&&t<=8);
}
// Read aligned dwords from conventional PCI config space. No writes.
// Refuse cycles, invalid pointers and truncated known capability bodies.
// Unknown capability IDs are skipped; no assumptions about their length.
template<class Read> Info inspect(uint8_t header,Read read){
    Info out,bad;bad.state=State::Malformed;
    uint32_t status=read(4);
    if(status==0xffffffffu)return bad;
    if(!(status&(1u<<20)))return out;
    unsigned type=header&127;
    if(type>1){out.state=State::Unsupported;return out;}
    unsigned pos=read(0x34)&255;
    if(!pos)return bad;
    uint64_t visited=0;
    uint8_t offsets[48]{};
    while(pos){
        if(pos<0x40||pos>0xfc||(pos&3)||out.count>=48)return bad;
        uint64_t bit=1ULL<<((pos-0x40)/4);
        if(visited&bit)return bad;
        visited|=bit;
        offsets[out.count++]=uint8_t(pos);
        uint32_t v=read(uint8_t(pos));
        unsigned id=v&255;
        if(!id||id==255)return bad;
        uint8_t* field=nullptr;
        switch(id){
            case 1:field=&out.pm;break;
            case 5:field=&out.msi;break;
            case 0x11:field=&out.msix;break;
            case 0x10:field=&out.express;break;
        }
        if(field){if(*field)return bad;*field=uint8_t(pos);}
        pos=(v>>8)&255;
    }
    auto fits=[&](unsigned start,unsigned bytes){
        if(!start||bytes>256-start)return false;
        for(unsigned i=0;i<out.count;i++)
            if(offsets[i]>start&&offsets[i]<start+bytes)return false;
        return true;
    };
    if(out.pm&&!fits(out.pm,8))return bad;
    if(out.msix&&!fits(out.msix,12))return bad;
    if(out.msi){
        unsigned ctl=read(out.msi)>>16;
        // 64-bit address and per-vector masking add optional registers.
        unsigned length=10+((ctl&0x80)?4:0)+((ctl&0x100)?10:0);
        if(!fits(out.msi,length))return bad;
    }
    if(out.express){
        unsigned flags=read(out.express)>>16;
        out.version=flags&15;out.type=(flags>>4)&15;
        if(!out.version||out.version>2||!fits(out.express,12))return bad;
        if(link_type(out.type)){
            if(!fits(out.express,20))return bad;
            uint32_t cap=read(uint8_t(out.express+12));
            uint32_t stat=read(uint8_t(out.express+16))>>16;
            if(cap!=0xffffffffu&&stat!=0xffffu){
                out.max_speed=cap&15;out.max_width=(cap>>4)&63;
                out.speed=stat&15;out.width=(stat>>4)&63;
                out.link_known=out.max_speed&&out.max_width&&out.speed&&out.width;
            }
        }
    }
    out.state=State::Valid;return out;
}
}
