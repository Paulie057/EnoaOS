// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../common/i2c_hid.h"
#include <cassert>
#include <cstdio>

int main() {
    using namespace i2c_hid;
    uint8_t raw[30]{};
    auto put = [&](unsigned off, unsigned v) { raw[off]=uint8_t(v); raw[off+1]=uint8_t(v>>8); };
    put(0,30); put(2,0x100); put(4,128); put(6,1); put(8,2); put(10,64);
    put(12,3); put(14,0); put(16,5); put(18,6); put(20,0x1234); put(22,0xabcd);
    Descriptor d;
    assert(parse(raw,sizeof raw,d) && d.report_length==128 && d.input_length==64);
    assert(d.vendor==0x1234 && d.product==0xabcd && !d.output_length);
    for (unsigned n=0;n<30;n++) assert(!parse(raw,n,d) && !d.report_length);
    assert(!parse(nullptr,30,d));
    put(0,29); assert(!parse(raw,30,d)); put(0,30);
    put(2,0x200); assert(!parse(raw,30,d)); put(2,0x100);
    put(4,4097); assert(!parse(raw,30,d)); put(4,128);
    put(10,2); assert(!parse(raw,30,d)); put(10,64);
    put(14,4097); assert(!parse(raw,30,d)); put(14,0);
    put(6,0); assert(parse(raw,30,d));
    uint8_t frame[8]={5,0,1,2,3,0xff,0xff,0xff};
    auto in=decode_input(frame,8,64,false);
    assert(in.kind==InputKind::Report && in.length==3 && in.payload[2]==3);
    assert(decode_input(frame,4,64,false).kind==InputKind::Invalid);
    assert(decode_input(frame,8,64,true).kind==InputKind::Invalid);
    assert(decode_input(frame,8,4,false).kind==InputKind::Invalid);
    frame[0]=0;
    assert(decode_input(frame,8,64,true).kind==InputKind::ResetComplete);
    assert(decode_input(frame,8,64,false).kind==InputKind::Invalid);
    frame[0]=2; assert(decode_input(frame,8,64,false).kind==InputKind::Invalid);
    frame[0]=255; frame[1]=255; assert(decode_input(frame,8,64,false).kind==InputKind::Invalid);
    assert(bus_class(0x0c,5)==BusClass::SmBus);
    assert(bus_class(0x0c,0x80)==BusClass::SerialOther);
    assert(bus_class(0x0c,3)==BusClass::Other);
    assert(bus_class(2,0x80)==BusClass::Other);
    std::puts("I2C HID framing and descriptor checks passed");
}
