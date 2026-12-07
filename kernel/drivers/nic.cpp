// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "nic.h"
#include "e1000.h"
#include "pcnet.h"

namespace {
const nic::Driver E1000 {"Intel PRO/1000 MT Desktop (82540EM)", e1000::link_up, e1000::transmit, e1000::receive};
nic::Driver PCNET {"AMD PCnet", pcnet::link_up, pcnet::transmit, pcnet::receive};
}

const nic::Driver* nic::probe(uint8_t mac[6]) {
    if (e1000::init(mac)) return &E1000;
    if (pcnet::init(mac)) { PCNET.model = pcnet::model(); return &PCNET; }
    return nullptr;
}
