// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include "platform_acpi.h"

namespace acpi_shutdown {
struct Ports {
    bool valid = false;
    uint16_t a = 0, b = 0, smi = 0;
    uint8_t enable = 0;
};

// Only the currently supported System I/O PM1 control path is accepted.
// A present extended GAS takes precedence over a legacy address.
inline Ports ports(const uint8_t* f, size_t n) {
    auto power = platform_acpi::power(f, n);
    if (!power.present || power.reduced() || f[89] != 2) return {};
    auto control = [&](size_t legacy, size_t extended, uint16_t& out) {
        if (n >= extended + 12 && platform_acpi::le64(f + extended + 4)) {
            auto r = platform_acpi::gas(f, n, extended, 16, 2);
            if (r.state != platform_acpi::RegState::Io || (r.address & 1)) return false;
            out = uint16_t(r.address);
            return true;
        }
        uint32_t port = platform_acpi::le(f + legacy, 4);
        if (port > 0xfffe || (port & 1)) return false;
        out = uint16_t(port);
        return true;
    };
    Ports p;
    if (!control(64, 172, p.a) || !control(68, 184, p.b) ||
        !p.a || p.a == p.b) return {};
    uint32_t smi = platform_acpi::le(f + 48, 4);
    if (smi <= 0xffff && smi != p.a && smi != uint32_t(p.a)+1 &&
        (!p.b || (smi != p.b && smi != uint32_t(p.b)+1))) {
        p.smi = uint16_t(smi);
        p.enable = f[52];
    }
    p.valid = true;
    return p;
}
inline bool sci_enabled(uint16_t value) { return value != 0xffff && (value & 1); }
inline uint16_t sleep_value(uint16_t previous, uint16_t type, bool enable) {
    return uint16_t((previous & ~0x3c00u) | ((type & 7u) << 10) | (enable ? 0x2000u : 0));
}
}
