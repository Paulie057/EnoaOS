// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "rtc.h"
#include "../lib/spinlock.h"

namespace { SpinLock cmos_lock; }
#include "../arch/x86_64/cpu.h"
#include "../lib/sync.h"

namespace {

uint8_t cmos(uint8_t reg) {
    cpu::outb(0x70, reg | 0x80);   // keep NMI disabled bit set while reading
    return cpu::inb(0x71);
}

bool updating() { return cmos(0x0A) & 0x80; }

struct Raw { uint8_t s, m, h, d, mo, y, c; };

Raw read_raw() {
    while (updating()) cpu::pause();
    return Raw{cmos(0x00), cmos(0x02), cmos(0x04), cmos(0x07), cmos(0x08), cmos(0x09), cmos(0x32)};
}

inline uint8_t bcd(uint8_t v) { return (v & 0x0F) + (v >> 4) * 10; }

}

namespace rtc {

DateTime now() {
    SpinGuard g(cmos_lock);                   // index/data port pair: one reader at a time
    Raw a, b;
    do { a = read_raw(); b = read_raw(); }
    while (a.s != b.s || a.m != b.m || a.h != b.h || a.d != b.d || a.mo != b.mo || a.y != b.y);

    uint8_t regb = cmos(0x0B);
    bool pm = a.h & 0x80;
    a.h &= 0x7F;
    if (!(regb & 0x04)) {   // BCD
        a.s = bcd(a.s); a.m = bcd(a.m); a.h = bcd(a.h); a.d = bcd(a.d); a.mo = bcd(a.mo); a.y = bcd(a.y);
        a.c = bcd(a.c);
    }
    if (!(regb & 0x02)) a.h = a.h % 12 + (pm ? 12 : 0);   // 12h mode
    uint16_t year = (a.c >= 19 && a.c <= 21) ? a.c * 100 + a.y : 2000 + a.y;
    return DateTime{year, a.mo, a.d, a.h, a.m, a.s};
}

uint64_t to_unix(const DateTime& t) {
    // days from civil (Howard Hinnant)
    int y = t.year - (t.month <= 2);
    int era = y / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned mp = (t.month + 9) % 12;
    unsigned doy = (153 * mp + 2) / 5 + t.day - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    int64_t days = (int64_t)era * 146097 + doe - 719468;
    return (uint64_t)(days * 86400 + t.hour * 3600 + t.minute * 60 + t.second);
}

uint64_t unix_time() { return to_unix(now()); }

}
