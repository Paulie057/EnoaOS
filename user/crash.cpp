// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// crash - user-mode fault; the kernel must kill only this process.
#include "lib/enoa.h"
using namespace enoa;

int main() {
    print("Zapisuji na adresu 0x0 ...\n");
    *(volatile int*)0 = 42;
    print("tohle by se nemelo vypsat\n");
    return 0;
}
