// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// par - parallel speed-up on several CPU cores.
//   usage: par [N] [sys]   runs one task alone, then N identical tasks at once (default 4)
//          sys:  the task makes a system call every 200 iterations (kernel entry scaling)
//          file: each task writes, re-reads and deletes its own files (VFS stress)
#include "lib/enoa.h"
using namespace enoa;

static bool sys_mode, file_mode;

// File stress for one worker: returns 0 when every byte read back matches.
static int file_work(int id) {
    char path[64]; static uint8_t buf[4096], back[4096];
    int bad = 0;
    for (int round = 0; round < 6; round++) {
        int n = 0; const char* base = "/tmp/par-";
        for (const char* c = base; *c; c++) path[n++] = *c;
        path[n++] = (char)('a' + id); path[n++] = (char)('0' + round); path[n] = 0;
        int fd = open(path, sys::O_WRITE | sys::O_CREATE | sys::O_TRUNC);
        if (fd < 0) return 100 + round;
        for (int chunk = 0; chunk < 16; chunk++) {             // 64 KiB
            for (int i = 0; i < 4096; i++) buf[i] = (uint8_t)(i * 7 + chunk * 13 + id * 31 + round);
            if (write_all(fd, buf, 4096) != 4096) { close(fd); return 120; }
        }
        close(fd);
        fd = open(path, sys::O_READ);
        if (fd < 0) return 130;
        for (int chunk = 0; chunk < 16; chunk++) {
            if (read(fd, back, 4096) != 4096) { close(fd); return 140; }
            for (int i = 0; i < 4096; i++) if (back[i] != (uint8_t)(i * 7 + chunk * 13 + id * 31 + round)) bad++;
        }
        close(fd);
        if (unlink(path) != 0) return 150;
    }
    return bad ? 1 : 0;
}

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
    if (!strncmp(a, "workerf", 7)) return file_work(a[7] - '0');
    if (!strncmp(a, "worker", 6)) { sys_mode = a[6] == 's'; return (int)(work() & 0x7F); }
    int n = 0; while (*a >= '0' && *a <= '9') n = n * 10 + (*a++ - '0');
    while (*a == ' ') a++;
    sys_mode = !strcmp(a, "sys");
    file_mode = !strcmp(a, "file");
    if (file_mode) {
        mkdir("/tmp");
        uint64_t t = uptime_ms();
        int pids[32]; char arg[16] = "workerf0";
        for (int i = 0; i < n && i < 10; i++) { arg[7] = (char)('0' + i); pids[i] = spawn("par", arg); }
        int failed = 0;
        for (int i = 0; i < n && i < 10; i++) { int r = wait(pids[i]); if (r) { failed++; printf("par file: uloha %d skoncila kodem %d\n", i, r); } }
        printf("par file: %d procesu, %d KiB zapsano a overeno za %lu ms, chyb %d\n", n < 10 ? n : 10,
               (n < 10 ? n : 10) * 6 * 64, uptime_ms() - t, failed);
        return failed ? 1 : 0;
    }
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
