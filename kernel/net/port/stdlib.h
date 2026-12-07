// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
#pragma once
static inline int atoi(const char* s) {
    unsigned n = 0;
    while (*s >= '0' && *s <= '9' && n <= 214748363u) n = n * 10 + (*s++ - '0');
    return (int)n;
}
