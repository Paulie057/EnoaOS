// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

namespace network_pci {
enum class Kind { Other, Ethernet, WirelessOrOther };
inline Kind kind(uint8_t cls, uint8_t sub) {
    if (cls != 2) return Kind::Other;
    return sub == 0 ? Kind::Ethernet : Kind::WirelessOrOther;
}
// Diagnostic labels only. Never use these IDs to bind a legacy driver.
inline const char* modern_model(uint16_t vendor, uint16_t device, uint8_t cls, uint8_t sub) {
    if (kind(cls, sub) != Kind::Ethernet) return nullptr;
    if (vendor == 0x8086) {
        switch (device) {
        case 0x15f2: return "Intel I225-LM/T1";
        case 0x15f3: return "Intel I225-V";
        case 0x125b: return "Intel I226-LM";
        case 0x125c: return "Intel I226-V";
        case 0x125d: return "Intel I226-IT";
        }
    }
    if (vendor == 0x10ec) {
        if (device == 0x8125) return "Realtek RTL8125";
        if (device == 0x8126) return "Realtek RTL8126";
    }
    return nullptr;
}
inline bool intel_link(uint32_t status) { return status != 0xffffffffu && (status & 2); }
inline bool realtek_link(uint8_t status) { return status != 0xff && (status & 2); }

enum class State { NoDriver, InterfaceFailed, DhcpFailed, LinkDown, Configuring, Configured };
inline State state(bool driver, bool interface_ready, bool dhcp_started, bool link, bool address) {
    if (!driver) return State::NoDriver;
    if (!interface_ready) return State::InterfaceFailed;
    if (!dhcp_started) return State::DhcpFailed;
    if (!link) return State::LinkDown;
    return address ? State::Configured : State::Configuring;
}
}
