// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include "dw_i2c.h"
#include "i2c_hid.h"

namespace i2c_hid {
// Address and descriptor register must come from a trusted enumerated
// firmware device. This is not a bus scan.
template<class Master>
dw_i2c::Result fetch_descriptor(Master& bus,uint8_t address,uint16_t reg,
                               Descriptor& out,unsigned polls) {
    out={};
    uint8_t prefix[2]={uint8_t(reg),uint8_t(reg>>8)};
    uint8_t raw[descriptor_bytes]{};
    auto result=bus.transfer(address,prefix,sizeof prefix,raw,sizeof raw,polls);
    if(result.error!=dw_i2c::Error::Ok)return result;
    if(!parse(raw,sizeof raw,out))return {dw_i2c::Error::Invalid};
    return result;
}
}
