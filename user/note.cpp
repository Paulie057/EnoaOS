// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// note - append lines to a text file (writes through OPEN/WRITE).  usage: run note poznamky.txt
#include "lib/enoa.h"
using namespace enoa;

int main() {
    const char* path = *args() ? args() : "poznamky.txt";
    int fd = open(path, sys::O_WRITE | sys::O_CREATE | sys::O_APPEND);
    if (fd < 0) { printf("note: nelze otevrit %s (chyba %d)\n", path, fd); return 1; }
    printf("Pis radky do %s, prazdny radek = konec.\n", path);
    char line[200];
    int lines = 0;
    for (;;) {
        print("> ");
        int n = read_line(line, sizeof(line) - 1);
        if (n <= 0) break;
        line[n] = '\n';
        if (write(fd, line, n + 1) != n + 1) { print("note: zapis selhal\n"); break; }
        lines++;
    }
    close(fd);
    printf("Ulozeno %d radku.\n", lines);
    return 0;
}
