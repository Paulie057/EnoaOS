// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace dw_i2c {
enum Reg : unsigned {
    CON=0x00, TAR=0x04, DATA=0x10, INTR_MASK=0x30, RAW=0x34,
    CLR_INTR=0x40, ENABLE=0x6c, STATUS=0x70, ABORT_SOURCE=0x80,
    ENABLE_STATUS=0x9c, COMP_TYPE=0xfc
};
constexpr uint32_t type_id=0x44570140;
constexpr uint32_t READ=1u<<8, STOP=1u<<9, RESTART=1u<<10;
constexpr uint32_t ABORT=1u<<6, STOP_DET=1u<<9, FIFO_ERROR=7;
constexpr uint32_t ACTIVITY=1, TFNF=2, TFE=4, RFNE=8;
enum class Error { Ok, Invalid, Unsupported, Busy, Timeout, Abort, Fifo, EarlyStop, Inaccessible, Fenced };
struct Result { Error error; uint32_t abort_source=0; };

// Transport core only: caller must own an already clocked, powered and
// timing-configured DesignWare controller, with exclusive access. No PCI
// binding or bus discovery. Requires a revision supporting STOP/RESTART
// commands and empty-TX FIFO hold. IO supplies read/write and pause().
template<class Io> class Master {
    Io& io;
    bool fenced_=false;
    unsigned budget=0;
    Error failure=Error::Ok;
    uint32_t source=0;

    bool read(unsigned reg,uint32_t& v) {
        v=io.read(reg);
        if(v==0xffffffffu){failure=Error::Inaccessible;return false;}
        return true;
    }
    bool tick() {
        if(!budget){failure=Error::Timeout;return false;}
        --budget;io.pause();return true;
    }
    bool wait_enable(bool enabled) {
        uint32_t v;
        for(;;){
            if(!read(ENABLE_STATUS,v))return false;
            if(bool(v&1)==enabled)return true;
            if(!tick())return false;
        }
    }
    bool events(bool allow_stop, bool& stopped) {
        uint32_t raw;
        if(!read(RAW,raw))return false;
        if(raw&ABORT){
            source=io.read(ABORT_SOURCE);
            failure=Error::Abort;return false;
        }
        if(raw&FIFO_ERROR){failure=Error::Fifo;return false;}
        stopped=raw&STOP_DET;
        if(stopped&&!allow_stop){failure=Error::EarlyStop;return false;}
        return true;
    }
    bool wait_status(uint32_t mask,bool allow_stop) {
        for(;;){
            bool stopped;
            if(!events(allow_stop,stopped))return false;
            uint32_t status;
            if(!read(STATUS,status))return false;
            if((status&mask)==mask)return true;
            if(stopped){failure=Error::EarlyStop;return false;}
            if(!tick())return false;
        }
    }
    Result finish() {
        Result result{failure,source};
        // Separate finite cleanup allowance even if the transfer timed out.
        budget=1024;
        io.write(ENABLE,0);
        if(!wait_enable(false)){fenced_=true;return {Error::Fenced,source};}
        (void)io.read(CLR_INTR);
        return result;
    }
public:
    explicit Master(Io& backend):io(backend){}
    bool fenced() const{return fenced_;}
    Result transfer(uint8_t address,const uint8_t* tx,size_t tx_n,
                    uint8_t* rx,size_t rx_n,unsigned polls) {
        if(fenced_)return {Error::Fenced};
        if(address<0x08||address>0x77||(!tx_n&&!rx_n)||
           (tx_n&&!tx)||(rx_n&&!rx)||tx_n>4096||rx_n>4096||!polls||polls>1000000)
            return {Error::Invalid};
        budget=polls;failure=Error::Ok;source=0;
        uint32_t v;
        if(!read(COMP_TYPE,v))return {failure};
        if(v!=type_id)return {Error::Unsupported};
        if(!read(ENABLE_STATUS,v))return {failure};
        if(v&1)return {Error::Busy};
        if(!read(STATUS,v))return {failure};
        if(v&ACTIVITY)return {Error::Busy};
        if(!read(CON,v))return {failure};
        // Standard/fast timing is configured by the platform; reject
        // unsupported speed and slave/10-bit configurations.
        if((v&6)!=2&&(v&6)!=4)return {Error::Unsupported};
        io.write(INTR_MASK,0);
        io.write(CON,(v&6)|1|(1u<<5)|(1u<<6));
        io.write(TAR,address);
        (void)io.read(CLR_INTR);
        io.write(ENABLE,1);
        if(!wait_enable(true))return finish();
        for(size_t i=0;i<tx_n;++i){
            if(!wait_status(TFNF,false))return finish();
            io.write(DATA,tx[i]|((i+1==tx_n&&!rx_n)?STOP:0));
        }
        for(size_t i=0;i<rx_n;++i){
            if(!wait_status(TFNF,false))return finish();
            bool last=i+1==rx_n;
            io.write(DATA,READ|((i==0&&tx_n)?RESTART:0)|(last?STOP:0));
            if(!wait_status(RFNE,last))return finish();
            uint32_t data;
            if(!read(DATA,data))return finish();
            rx[i]=uint8_t(data);
        }
        for(;;){
            bool stopped;
            if(!events(true,stopped))return finish();
            if(!read(STATUS,v))return finish();
            if(stopped&&(v&TFE)&&!(v&ACTIVITY))return finish();
            if(!tick())return finish();
        }
    }
};
}
