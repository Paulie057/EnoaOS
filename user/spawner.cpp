// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// spawner - process creation from userspace (SPAWN + WAIT).
#include "lib/enoa.h"
using namespace enoa;

int main() {
    printf("[spawner %d] spoustim 3x primes paralelne...\n", getpid());
    int pids[3];
    for (int i = 0; i < 3; i++) pids[i] = spawn("primes");
    for (int i = 0; i < 3; i++) printf("[spawner] proces %d skoncil s kodem %d\n", pids[i], wait(pids[i]));
    printf("[spawner] a ted crash:\n");
    int c = spawn("crash");
    printf("[spawner] crash skoncil s kodem %d, ja zijem dal.\n", wait(c));
    return 0;
}
