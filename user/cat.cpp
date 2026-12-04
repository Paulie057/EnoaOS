// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// cat - print files using the OPEN/READ/CLOSE syscalls.  usage: run cat /readme.txt
#include "lib/enoa.h"
using namespace enoa;

int main() {
    const char* path = args();
    if (!*path) { print("pouziti: cat SOUBOR\n"); return 1; }
    int fd = open(path);
    if (fd < 0) { printf("cat: %s: soubor nenalezen\n", path); return 2; }
    char buf[512];
    long n;
    while ((n = read(fd, buf, sizeof(buf))) > 0) write(buf, n);
    close(fd);
    return 0;
}
