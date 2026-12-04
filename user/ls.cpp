// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// ls - list a directory using READDIR.  usage: run ls /bin
#include "lib/enoa.h"
using namespace enoa;

int main() {
    const char* path = *args() ? args() : "/";
    sys::DirEntry e;
    int n = 0;
    while (readdir(path, n, &e) > 0) {
        if (e.is_dir) printf("  %s/\n", e.name);
        else          printf("  %s  (%lu B)\n", e.name, e.size);
        n++;
    }
    if (!n) printf("ls: %s je prazdny nebo neexistuje\n", path);
    return 0;
}
