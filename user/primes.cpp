// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// primes - CPU-bound work; the scheduler must keep the shell responsive.
#include "lib/enoa.h"
using namespace enoa;

int main() {
    uint64_t start = uptime_ms();
    unsigned count = 0, last = 0;
    for (unsigned n = 2; n < 600000; n++) {
        bool prime = true;
        for (unsigned d = 2; d * d <= n; d++) if (n % d == 0) { prime = false; break; }
        if (prime) { count++; last = n; }
    }
    printf("[primes %d] %u prvocisel pod 600000, nejvetsi %u, za %lu ms\n", getpid(), count, last, uptime_ms() - start);
    return 0;
}
