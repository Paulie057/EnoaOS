// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace utf8 {
inline unsigned encode(uint32_t c, char* out) {
    if (c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) c = '?';
    if (c < 0x80) { out[0] = (char)c; return 1; }
    if (c < 0x800) { out[0] = (char)(0xC0 | (c >> 6)); out[1] = (char)(0x80 | (c & 63)); return 2; }
    if (c < 0x10000) {
        out[0] = (char)(0xE0 | (c >> 12)); out[1] = (char)(0x80 | ((c >> 6) & 63));
        out[2] = (char)(0x80 | (c & 63)); return 3;
    }
    out[0] = (char)(0xF0 | (c >> 18)); out[1] = (char)(0x80 | ((c >> 12) & 63));
    out[2] = (char)(0x80 | ((c >> 6) & 63)); out[3] = (char)(0x80 | (c & 63)); return 4;
}

class Decoder {
public:
    void reset() { remaining_ = 0; value_ = minimum_ = 0; }
    bool feed(uint8_t byte, uint32_t& result) {
        if (remaining_ && (byte & 0xC0) == 0x80) {
            value_ = (value_ << 6) | (byte & 63);
            if (--remaining_) return false;
            result = value_ < minimum_ || value_ > 0x10FFFF || (value_ >= 0xD800 && value_ <= 0xDFFF) ? '?' : value_;
            return true;
        }
        reset();
        if (byte < 0x80) { result = byte; return true; }
        if (byte >= 0xC2 && byte <= 0xDF) { value_ = byte & 31; remaining_ = 1; minimum_ = 0x80; return false; }
        if (byte >= 0xE0 && byte <= 0xEF) { value_ = byte & 15; remaining_ = 2; minimum_ = 0x800; return false; }
        if (byte >= 0xF0 && byte <= 0xF4) { value_ = byte & 7; remaining_ = 3; minimum_ = 0x10000; return false; }
        result = '?'; return true;
    }
private:
    uint32_t value_ = 0, minimum_ = 0;
    unsigned remaining_ = 0;
};

// The line editor stores UTF-8 bytes but backspace removes a whole character.
inline size_t previous_start(const char* text, size_t length) {
    if (!length) return 0;
    size_t i = length - 1;
    while (i && ((uint8_t)text[i] & 0xC0) == 0x80) i--;
    return i;
}

constexpr unsigned FONT_GLYPHS = 386;
inline unsigned glyph(uint32_t c) { return c < 384 ? c : c == 0x20AC ? 384 : c == 0x2C7 ? 385 : '?'; }
}
