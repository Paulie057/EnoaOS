// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "nic.h"
#include "e1000.h"
#include "pcnet.h"
#include "rtl8169.h"

namespace {
nic::Driver E1000 {"Intel PRO/1000", e1000::link_up, e1000::transmit, e1000::receive};
nic::Driver PCNET {"AMD PCnet", pcnet::link_up, pcnet::transmit, pcnet::receive};
nic::Driver REALTEK {"Realtek", rtl8169::link_up, rtl8169::transmit, rtl8169::receive};
}

const nic::Driver* nic::probe(uint8_t mac[6]) {
    if (e1000::init(mac)) { E1000.model = e1000::model(); return &E1000; }
    if (rtl8169::init(mac)) { REALTEK.model = rtl8169::model(); return &REALTEK; }
    if (pcnet::init(mac)) { PCNET.model = pcnet::model(); return &PCNET; }
    return nullptr;
}
