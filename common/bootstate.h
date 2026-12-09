// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
//
// A/B system slots: which copy of the system EnoaBoot starts.
//
// The system lives either in the original ("legacy") layout - /EnoaOS/kernel.elf,
// /bin, /system - or in /EnoaOS/slots/a or /EnoaOS/slots/b. An update is
// written to the slot that is not running, verified, and only then marked
// `pending`; EnoaBoot tries it at most TRIES times and the kernel confirms a
// good start, which makes it `active`. Until then the previous system stays
// untouched and is started again when the tries run out.
//
// The state is kept twice (/EnoaOS/bootstate.0 and .1), each record with a
// sequence number and a CRC. A writer always overwrites the older copy, so a
// power loss while writing leaves the other, complete copy in charge.
// Shared by the loader, the kernel and tests/bootstate_test.cpp.
#pragma once
#include <stdint.h>

namespace enoa::bootstate {

constexpr uint32_t MAGIC = 0x534F4E45;          // "ENOS"
constexpr uint8_t  LEGACY = 0, SLOT_A = 1, SLOT_B = 2, NONE = 0xFF;
constexpr uint8_t  TRIES = 3;

struct State {
    uint32_t magic;
    uint32_t seq;          // higher = newer
    uint8_t  active;       // last confirmed system: LEGACY, SLOT_A or SLOT_B
    uint8_t  pending;      // system waiting for its first good start, or NONE
    uint8_t  tries;        // starts of `pending` left
    uint8_t  once;         // start this system once (boot menu, rollback test), or NONE
    char     version[2][16];   // version in slot a / slot b ("" = empty or incomplete)
    uint32_t crc;          // CRC-32 of everything above
};
static_assert(sizeof(State) == 48, "boot state record layout");

inline uint32_t crc32(const void* data, uint32_t n) {
    const uint8_t* p = (const uint8_t*)data;
    uint32_t c = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < n; i++) {
        c ^= p[i];
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
    }
    return ~c;
}
inline void seal(State& s) { s.magic = MAGIC; s.crc = crc32(&s, sizeof(State) - 4); }
inline bool valid(const State& s) {
    return s.magic == MAGIC && s.crc == crc32(&s, sizeof(State) - 4) && s.active <= SLOT_B &&
           (s.pending == NONE || (s.pending >= SLOT_A && s.pending <= SLOT_B && s.pending != s.active)) &&
           (s.once == NONE || s.once <= SLOT_B);
}

// The newer valid copy; `which` gets its index (0/1), -1 if neither is valid
// (then the legacy system starts and nothing is written until an update).
inline State pick(const State* c0, const State* c1, int& which) {
    bool v0 = c0 && valid(*c0), v1 = c1 && valid(*c1);
    which = v0 && v1 ? ((int32_t)(c1->seq - c0->seq) > 0 ? 1 : 0) : v0 ? 0 : v1 ? 1 : -1;
    State s{};
    if (which == 0) s = *c0; else if (which == 1) s = *c1;
    else { s.magic = MAGIC; s.active = LEGACY; s.pending = NONE; s.once = NONE; }
    return s;
}

// Index of the copy to overwrite with the next state.
inline int next_copy(int which) { return which == 0 ? 1 : 0; }

struct Decision { uint8_t slot; bool trial; bool state_changed; };

// What to start now; consumes one try of a pending system or a one-time
// choice. The caller writes `s` back (seq+1, other copy) when state_changed.
inline Decision decide(State& s) {
    if (s.once != NONE) {
        uint8_t slot = s.once;
        s.once = NONE;
        return {slot, false, true};
    }
    if (s.pending != NONE) {
        if (s.tries > 0) { s.tries--; return {s.pending, true, true}; }
        s.pending = NONE;                       // never confirmed: give up on it
        return {s.active, false, true};
    }
    return {s.active, false, false};
}

inline char slot_letter(uint8_t slot) { return slot == SLOT_A ? 'a' : slot == SLOT_B ? 'b' : 'L'; }
inline uint8_t other(uint8_t slot) { return slot == SLOT_A ? SLOT_B : SLOT_A; }   // update target (legacy -> a)

} // namespace enoa::bootstate
