// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// ping - ICMP echo.  usage: ping HOST [-c COUNT]
#include "lib/enoa.h"
using namespace enoa;

static int to_int(const char* s) { int v = 0; while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0'); return v; }

int main() {
    char host[128] = ""; int count = 4;
    const char* a = args();
    while (*a) {
        while (*a == ' ') a++;
        if (!*a) break;
        if (a[0] == '-' && a[1] == 'c') { a += 2; while (*a == ' ') a++; count = to_int(a); while (*a && *a != ' ') a++; continue; }
        int n = 0; while (*a && *a != ' ' && n < 127) host[n++] = *a++;
        host[n] = 0;
        while (*a && *a != ' ') a++;
    }
    if (!host[0] || count <= 0 || count > 1000) { print("pouziti: ping HOST [-c POCET]\n"); return 2; }
    uint8_t ip[4];
    int r = resolve(host, ip);
    if (r < 0) { printf("ping: %s: %s\n", host, error_text(r)); return 1; }
    printf("PING %s (%u.%u.%u.%u): 32 B dat\n", host, ip[0], ip[1], ip[2], ip[3]);
    int ok = 0; long min = 0, max = 0, sum = 0;
    for (int seq = 1; seq <= count; seq++) {
        uint64_t sent = uptime_ms();
        long us = ping(ip, (uint16_t)seq, 2000);
        if (us >= 0) {
            printf("odpoved od %u.%u.%u.%u: seq=%d cas=%ld.%03ld ms\n", ip[0], ip[1], ip[2], ip[3], seq, us / 1000, us % 1000);
            if (!ok || us < min) min = us;
            if (us > max) max = us;
            sum += us; ok++;
        } else if (us == sys::E_NETDOWN) { printf("ping: %s\n", error_text(us)); return 1; }
        else printf("seq=%d: bez odpovedi\n", seq);
        if (seq < count) { uint64_t spent = uptime_ms() - sent; if (spent < 1000) sleep_ms(1000 - spent); }
    }
    printf("--- %s: odeslano %d, prijato %d, ztraceno %d %%\n", host, count, ok, (count - ok) * 100 / count);
    if (ok) printf("cas min/prum/max = %ld.%03ld/%ld.%03ld/%ld.%03ld ms\n",
                   min / 1000, min % 1000, sum / ok / 1000, sum / ok % 1000, max / 1000, max % 1000);
    return ok ? 0 : 1;
}
