// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

namespace hda_topology {
// Expanded connection lists are bounded to the seven-bit widget ID space.
// Keep the original order (including duplicates) for later selector indices.
struct Connections {
    uint8_t node[128]{};
    unsigned count=0;
    bool append(unsigned raw,bool wide,unsigned first,unsigned end){
        const unsigned flag=wide?0x8000:0x80;
        const unsigned target=raw&(flag-1);
        if(first==0||end>128||first>=end||target<first||target>=end)return false;
        unsigned start=target;
        if(raw&flag){
            if(!count||target<=node[count-1])return false;
            start=unsigned(node[count-1])+1;
        }
        if(target-start+1>128-count)return false;
        for(unsigned n=start;n<=target;n++)node[count++]=uint8_t(n);
        return true;
    }
};
template<class Read>
bool decode(uint32_t length,unsigned first,unsigned end,Read read,Connections& out){
    out.count=0;
    if(length==0xffffffffu)return false;
    bool wide=length&0x80;
    unsigned count=length&0x7f,step=wide?2:4,shift=wide?16:8;
    for(unsigned i=0;i<count;i+=step){
        uint32_t word=0;
        if(!read(i,word))return false;
        for(unsigned j=0;j<step&&i+j<count;j++)
            if(!out.append((word>>(j*shift))&(wide?0xffffu:0xffu),wide,first,end))
                return false;
    }
    return true;
}
enum class Kind:uint8_t {None,Converter,Mixer,Selector,Pin};
struct Route {
    // Sink to source; input_index[i] selects node[i+1] at node[i].
    uint8_t node[128]{},input_index[127]{};
    unsigned count=0;
};
struct Graph {
    Kind kind[128]{};
    // Zero = absent. Otherwise index+1 in the expanded connection list.
    uint8_t input[128][128]{};
    void connect(unsigned from,const Connections& links){
        if(!from||from>=128)return;
        // A complete list replaces the old list, never appends stale links.
        for(unsigned to=0;to<128;to++)input[from][to]=0;
        for(unsigned i=0;i<links.count&&i<128;i++){
            unsigned to=links.node[i];
            if(to&&to<128&&!input[from][to])input[from][to]=uint8_t(i+1);
        }
    }
    // A structural path only: no power, amplifier or selector state implied.
    bool plan(unsigned pin,Route& out) const {
        out={};
        if(!pin||pin>=128||kind[pin]!=Kind::Pin)return false;
        uint8_t queue[128]{},parent[128]{};
        bool seen[128]{};
        unsigned head=0,tail=0;
        queue[tail++]=uint8_t(pin);seen[pin]=true;
        while(head<tail){
            unsigned from=queue[head++];
            if(kind[from]==Kind::Converter){
                unsigned n=from,count=1;
                while(n!=pin){n=parent[n];++count;}
                out.count=count;n=from;
                for(unsigned pos=count;pos>0;){
                    --pos;out.node[pos]=uint8_t(n);
                    if(pos){unsigned p=parent[n];out.input_index[pos-1]=input[p][n]-1;n=p;}
                }
                return true;
            }
            for(unsigned to=1;to<128;to++){
                if(seen[to]||!input[from][to])continue;
                if(kind[to]!=Kind::Converter&&kind[to]!=Kind::Mixer&&kind[to]!=Kind::Selector)continue;
                seen[to]=true;parent[to]=uint8_t(from);
                queue[tail++]=uint8_t(to);
            }
        }
        return false;
    }
    bool route(unsigned pin,uint8_t& converter,unsigned& hops) const {
        converter=0;hops=0;
        Route p;
        if(!plan(pin,p))return false;
        converter=p.node[p.count-1];hops=p.count-1;return true;
    }
};
}
