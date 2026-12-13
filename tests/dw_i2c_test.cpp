// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../common/dw_i2c.h"
#include "../common/i2c_hid_transport.h"
#include <cassert>
#include <cstdio>
#include <vector>

using namespace dw_i2c;
struct Fake {
    bool enabled=false, stuck_enable=false, stuck_disable=false, busy=false;
    bool no_rx=false, no_tx=false, abort=false, early=false, inaccessible=false;
    unsigned pauses=0, writes=0, target=0;
    uint32_t raw=0, con=2;
    unsigned pending=0, next=0;
    std::vector<uint32_t> commands;
    uint32_t read(unsigned reg) {
        switch(reg) {
        case COMP_TYPE: return inaccessible?0xffffffffu:type_id;
        case ENABLE_STATUS: return enabled;
        case STATUS: return (busy?ACTIVITY:0)|(no_tx?0:TFNF)|TFE|(pending&&!no_rx?RFNE:0);
        case RAW: return raw;
        case CON: return con;
        case ABORT_SOURCE: return 1;
        case CLR_INTR: raw=0; return 0;
        case DATA: assert(pending); --pending; return ++next;
        default: return 0;
        }
    }
    void write(unsigned reg,uint32_t value) {
        ++writes;
        switch(reg) {
        case ENABLE:
            if(value&&!stuck_enable)enabled=true;
            if(!value&&!stuck_disable)enabled=false;
            break;
        case CON: con=value;break;
        case TAR: target=value;break;
        case DATA:
            assert(enabled);
            commands.push_back(value);
            if(value&READ)++pending;
            if(value&STOP)raw|=STOP_DET;
            if(early)raw|=STOP_DET;
            if(abort)raw|=ABORT;
            break;
        }
    }
    void pause(){++pauses;}
};
struct DescriptorBus {
    bool corrupt=false, fail=false;
    Result transfer(uint8_t address,const uint8_t* tx,size_t tx_n,uint8_t* rx,size_t rx_n,unsigned polls) {
        assert(address==0x2c && tx_n==2 && tx[0]==0x34 && tx[1]==0x12 && rx_n==30 && polls==50);
        if(fail)return {Error::Abort,1};
        for(size_t i=0;i<rx_n;++i)rx[i]=0;
        rx[0]=corrupt?29:30;rx[3]=1;rx[4]=64;rx[10]=8;
        return {Error::Ok};
    }
};
int main(){
    {
        DescriptorBus bus; i2c_hid::Descriptor d;
        assert(i2c_hid::fetch_descriptor(bus,0x2c,0x1234,d,50).error==Error::Ok && d.input_length==8);
        bus.corrupt=true;
        assert(i2c_hid::fetch_descriptor(bus,0x2c,0x1234,d,50).error==Error::Invalid && !d.input_length);
        bus.fail=true;
        assert(i2c_hid::fetch_descriptor(bus,0x2c,0x1234,d,50).error==Error::Abort && !d.input_length);
    }
    uint8_t prefix[]={0x20,0}, output[3]{};
    {
        Fake f; Master m(f);
        assert(m.transfer(0x2c,prefix,2,output,3,100).error==Error::Ok);
        assert(f.target==0x2c && !f.enabled && f.commands.size()==5);
        assert(f.commands[0]==0x20 && f.commands[1]==0);
        assert(f.commands[2]==(READ|RESTART) && f.commands[3]==READ && f.commands[4]==(READ|STOP));
        assert(output[0]==1 && output[2]==3);
    }
    {
        Fake f; Master m(f);
        assert(m.transfer(0x2c,prefix,2,nullptr,0,100).error==Error::Ok);
        assert(f.commands.back()==STOP);
    }
    {
        Fake f; Master m(f);
        assert(m.transfer(0x2c,nullptr,0,output,1,100).error==Error::Ok);
        assert(f.commands[0]==(READ|STOP));
    }
    {
        Fake f; Master m(f);
        assert(m.transfer(0,prefix,2,nullptr,0,10).error==Error::Invalid && !f.writes);
        assert(m.transfer(0x2c,nullptr,2,nullptr,0,10).error==Error::Invalid && !f.writes);
        f.inaccessible=true;
        assert(m.transfer(0x2c,prefix,2,nullptr,0,10).error==Error::Inaccessible && !f.writes);
        f.inaccessible=false; f.busy=true;
        assert(m.transfer(0x2c,prefix,2,nullptr,0,10).error==Error::Busy && !f.writes);
    }
    {
        Fake f; f.abort=true; Master m(f);
        auto r=m.transfer(0x2c,prefix,2,output,3,10);
        assert(r.error==Error::Abort && r.abort_source==1 && !f.enabled);
    }
    {
        Fake f; f.early=true; Master m(f);
        assert(m.transfer(0x2c,prefix,2,output,3,10).error==Error::EarlyStop && !f.enabled);
    }
    {
        Fake f; f.no_rx=true; Master m(f);
        assert(m.transfer(0x2c,nullptr,0,output,3,5).error==Error::Timeout && f.pauses==5 && !f.enabled);
    }
    {
        Fake f; f.stuck_enable=true; Master m(f);
        assert(m.transfer(0x2c,prefix,2,nullptr,0,5).error==Error::Timeout && f.pauses==5);
    }
    {
        Fake f; f.no_tx=true; f.stuck_disable=true; Master m(f);
        assert(m.transfer(0x2c,prefix,2,nullptr,0,5).error==Error::Fenced && m.fenced());
        unsigned writes=f.writes;
        assert(m.transfer(0x2c,prefix,2,nullptr,0,5).error==Error::Fenced && f.writes==writes);
    }
    std::puts("DesignWare I2C transaction core passed");
}
