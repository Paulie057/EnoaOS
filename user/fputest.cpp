// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// fputest - two processes do floating point at the same time and verify their results.
#include "lib/enoa.h"
using namespace enoa;

static double series(double seed) {
    double acc = 0;
    for (int i = 1; i < 2000000; i++) {
        acc += seed / (double)i;
        if ((i & 0xFFFF) == 0) yield();          // force lots of context switches
    }
    return acc;
}

int main() {
    const char* a = args();
    if (*a) {                                     // worker
        double seed = a[0] - '0';
        double r1 = series(seed), r2 = series(seed);
        bool ok = r1 == r2;
        printf("[fputest %d] seed %d: %f %s\n", getpid(), (int)seed, r1, ok ? "OK" : "NESHODA!");
        return ok ? 0 : 1;
    }
    print("fputest: spoustim 3 procesy s SSE vypocty...\n");
    int p1 = spawn("fputest", "1"), p2 = spawn("fputest", "2"), p3 = spawn("fputest", "3");
    int bad = (wait(p1) != 0) + (wait(p2) != 0) + (wait(p3) != 0);
    printf("fputest: %s\n", bad ? "CHYBA - stav FPU se michal" : "vsechny vysledky sedi, FPU stav je izolovany");
    return bad;
}
