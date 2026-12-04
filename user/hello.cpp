// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// hello - first EnoaOS user program: syscalls + keyboard input.
#include "lib/enoa.h"
using namespace enoa;

int main() {
    printf("Ahoj z ring 3! Jsem proces %d, system bezi %lu ms.\n", getpid(), uptime_ms());
    print("Jak se jmenujes? ");
    char name[64];
    if (read_line(name, sizeof(name)) < 0) return 1;
    if (!name[0]) print("Nic? Tak treba priste.\n");
    else printf("Vitej v EnoaOS, %s!\n", name);
    return 0;
}
