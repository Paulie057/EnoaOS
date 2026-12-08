// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// par - parallel speed-up on several CPU cores.
//   usage: par [N] [sys]   runs one task alone, then N identical tasks at once (default 4)
//          sys: the task makes a system call every 200 iterations (kernel entry scaling)
#include "lib/enoa.h"
using namespace enoa;

static bool sys_mode;

static uint64_t work() {                       // ~fixed amount of integer work
    uint64_t x = 88172645463325252ULL, sum = 0;
    uint32_t n = sys_mode ? 30000000 : 150000000;
    for (uint32_t i = 0; i < n; i++) {
        x ^= x << 13; x ^= x >> 7; x ^= x << 17; sum += x % 1000003;
        if (sys_mode && i % 200 == 0) sum += uptime_ms() & 1 ? 0 : 0;   // a cheap system call
    }
    return sum;
}

int main() {
    const char* a = args();
    if (!strncmp(a, "worker", 6)) { sys_mode = a[6] == 's'; return (int)(work() & 0x7F); }
    int n = 0; while (*a >= '0' && *a <= '9') n = n * 10 + (*a++ - '0');
    while (*a == ' ') a++;
    sys_mode = !strcmp(a, "sys");
    if (n < 1 || n > 32) n = 4;
    uint64_t t0 = uptime_ms();
    int expect = (int)(work() & 0x7F);
    uint64_t one = uptime_ms() - t0;
    t0 = uptime_ms();
    int pids[32];
    for (int i = 0; i < n; i++) pids[i] = spawn("par", sys_mode ? "workers" : "worker");
    bool same = true;
    for (int i = 0; i < n; i++) same &= wait(pids[i]) == expect;
    uint64_t all = uptime_ms() - t0;
    uint64_t speed = all ? one * n * 100 / all : 0;
    printf("par%s: 1 uloha %lu ms, %d uloh najednou %lu ms, zrychleni %lu.%02lux, vysledky %s\n",
           sys_mode ? " sys" : "", one, n, all, speed / 100, speed % 100, same ? "sedi" : "NESEDI");
    return same ? 0 : 1;
}
