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

// Glyphs after U+0000..U+017F, sorted; tools/mkfont.py reads this list.
// Box drawing, blocks and arrows let full-screen programs draw frames.
constexpr uint16_t FONT_EXTRA[] = {
    0x02C7, 0x2013, 0x2014, 0x2022, 0x2026, 0x20AC, 0x2190, 0x2191, 0x2192, 0x2193,
    0x2500, 0x2502, 0x250C, 0x2510, 0x2514, 0x2518, 0x251C, 0x2524, 0x252C, 0x2534, 0x253C,
    0x2550, 0x2551, 0x2580, 0x2584, 0x2588, 0x2591, 0x2592, 0x2593,
    0x25A0, 0x25B2, 0x25B6, 0x25B8, 0x25BC, 0x25BE, 0x25C0, 0x25CB, 0x25CF,
    0x2605, 0x2713, 0x2717,
};
constexpr unsigned FONT_GLYPHS = 384 + sizeof(FONT_EXTRA) / sizeof(FONT_EXTRA[0]);
inline unsigned glyph(uint32_t c) {
    if (c < 384) return c;
    unsigned lo = 0, hi = sizeof(FONT_EXTRA) / sizeof(FONT_EXTRA[0]);
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if (FONT_EXTRA[mid] == c) return 384 + mid;
        if (FONT_EXTRA[mid] < c) lo = mid + 1; else hi = mid;
    }
    return '?';
}
}
