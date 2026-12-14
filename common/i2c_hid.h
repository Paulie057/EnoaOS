// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace i2c_hid {
constexpr unsigned descriptor_bytes = 30;
// Conservative implementation limits, not limits of the wire protocol.
constexpr unsigned max_report_descriptor = 4096;
constexpr unsigned max_transfer = 4096;
inline uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | (uint16_t(p[1]) << 8)); }

struct Descriptor {
    uint16_t report_length=0, report_register=0, input_register=0, input_length=0;
    uint16_t output_register=0, output_length=0, command_register=0, data_register=0;
    uint16_t vendor=0, product=0, version=0;
};
inline bool parse(const uint8_t* p, size_t n, Descriptor& out) {
    out = {};
    if (!p || n != descriptor_bytes || le16(p) != descriptor_bytes ||
        le16(p+2) != 0x0100) return false;
    Descriptor d{le16(p+4),le16(p+6),le16(p+8),le16(p+10),le16(p+12),
                 le16(p+14),le16(p+16),le16(p+18),le16(p+20),le16(p+22),le16(p+24)};
    if (!d.report_length || d.report_length > max_report_descriptor ||
        d.input_length < 3 || d.input_length > max_transfer ||
        (d.output_length && (d.output_length < 3 || d.output_length > max_transfer))) return false;
    // Register zero is legal; register numbers are not memory pointers.
    out = d;
    return true;
}

enum class InputKind { Invalid, ResetComplete, Report };
struct Input {
    InputKind kind=InputKind::Invalid;
    const uint8_t* payload=nullptr;
    size_t length=0;
};
// Input length includes its own two-byte prefix. A zero prefix is a reset
// completion only when the caller has an outstanding reset transaction.
inline Input decode_input(const uint8_t* p, size_t n, unsigned maximum, bool reset_pending) {
    if (!p || n < 2 || maximum < 3 || maximum > max_transfer || n > maximum) return {};
    unsigned length = le16(p);
    if (!length) return reset_pending ? Input{InputKind::ResetComplete,nullptr,0} : Input{};
    if (reset_pending || length < 3 || length > n || length > maximum) return {};
    return {InputKind::Report,p+2,length-2};
}

enum class BusClass { Other, SmBus, SerialOther };
inline BusClass bus_class(uint8_t cls, uint8_t sub) {
    if (cls != 0x0c) return BusClass::Other;
    if (sub == 5) return BusClass::SmBus;
    if (sub == 0x80) return BusClass::SerialOther;
    return BusClass::Other;
}
}
