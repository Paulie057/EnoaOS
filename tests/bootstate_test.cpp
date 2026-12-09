// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Host test of the A/B boot state: picking the newer valid copy, torn
// writes, tries running out, confirmation and one-time starts.
#include "../common/bootstate.h"
#include <cstdio>
#include <cstring>
using namespace enoa::bootstate;

static int failures;
static void expect(const char* n, bool ok) { std::printf("  %s %s\n", ok ? "ok  " : "FAIL", n); failures += !ok; }

int main() {
    int which;
    State none = pick(nullptr, nullptr, which);
    expect("no state: legacy system, nothing pending", which == -1 && none.active == LEGACY && none.pending == NONE);

    State a{}; a.seq = 5; a.active = LEGACY; a.pending = SLOT_A; a.tries = TRIES; a.once = NONE; seal(a);
    State b = a; b.seq = 6; b.active = SLOT_A; b.pending = NONE; seal(b);
    State s = pick(&a, &b, which);
    expect("newer valid copy wins", which == 1 && s.active == SLOT_A);
    State torn = b; torn.active = SLOT_B;              // write interrupted: CRC no longer matches
    s = pick(&a, &torn, which);
    expect("torn copy ignored, older complete copy used", which == 0 && s.pending == SLOT_A);
    State wrap = a; wrap.seq = 0xFFFFFFFFu; seal(wrap);
    State after = a; after.seq = 0; after.pending = NONE; after.active = SLOT_A; seal(after);
    s = pick(&wrap, &after, which);
    expect("sequence wrap-around handled", which == 1 && s.active == SLOT_A);
    State bad = a; bad.pending = LEGACY; seal(bad);
    expect("inconsistent record rejected", !valid(bad));

    s = a;
    int starts = 0;
    Decision d{};
    for (int i = 0; i < 10; i++) { d = decide(s); if (d.trial && d.slot == SLOT_A) starts++; else break; }
    expect("pending system tried exactly TRIES times", starts == TRIES);
    expect("then the previous system starts and the attempt is dropped", d.slot == LEGACY && s.pending == NONE && d.state_changed);
    d = decide(s);
    expect("steady state writes nothing", d.slot == LEGACY && !d.state_changed);

    s = a; s.once = LEGACY;
    d = decide(s);
    expect("one-time choice starts once and keeps the update pending", d.slot == LEGACY && !d.trial && s.pending == SLOT_A && s.once == NONE);
    expect("next copy alternates", next_copy(0) == 1 && next_copy(1) == 0 && next_copy(-1) == 0);
    expect("update target after legacy is a, after a is b", other(LEGACY) == SLOT_A && other(SLOT_A) == SLOT_B && other(SLOT_B) == SLOT_A);
    if (failures) { std::printf("%d failures\n", failures); return 1; }
    std::puts("PASS: A/B boot state");
}
