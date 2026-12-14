// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../common/network_pci.h"
#include <cassert>
#include <cstring>
#include <cstdio>

int main() {
    using namespace network_pci;
    assert(kind(2, 0) == Kind::Ethernet);
    assert(kind(2, 0x80) == Kind::WirelessOrOther);
    assert(kind(1, 0) == Kind::Other);
    assert(!std::strcmp(modern_model(0x8086, 0x15f3, 2, 0), "Intel I225-V"));
    assert(!std::strcmp(modern_model(0x8086, 0x125c, 2, 0), "Intel I226-V"));
    assert(!std::strcmp(modern_model(0x10ec, 0x8125, 2, 0), "Realtek RTL8125"));
    assert(!std::strcmp(modern_model(0x10ec, 0x8126, 2, 0), "Realtek RTL8126"));
    assert(!modern_model(0x8086, 0x15f3, 2, 0x80));
    assert(!modern_model(0x8086, 0x15f3, 1, 0));
    assert(!modern_model(0x1234, 0x15f3, 2, 0));
    assert(!modern_model(0x8086, 0x10d3, 2, 0));
    assert(intel_link(2) && !intel_link(0) && !intel_link(0xffffffffu));
    assert(realtek_link(2) && !realtek_link(0) && !realtek_link(0xff));
    assert(state(false, false, false, false, false) == State::NoDriver);
    assert(state(true, false, false, false, false) == State::InterfaceFailed);
    assert(state(true, true, false, true, false) == State::DhcpFailed);
    assert(state(true, true, true, false, true) == State::LinkDown);
    assert(state(true, true, true, true, false) == State::Configuring);
    assert(state(true, true, true, true, true) == State::Configured);
    std::puts("network PCI diagnostics passed");
}
