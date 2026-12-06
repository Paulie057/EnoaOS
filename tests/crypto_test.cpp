// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
//
// Host-side test of the kernel's SHA-512 and Ed25519 code against vectors
// produced by independent implementations (tests/gen_vectors.py).
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "../kernel/lib/ed25519.h"

static std::vector<uint8_t> unhex(const std::string& s) {
    std::vector<uint8_t> v;
    if (s == "-") return v;
    for (size_t i = 0; i + 1 < s.size(); i += 2) v.push_back((uint8_t)std::stoi(s.substr(i, 2), nullptr, 16));
    return v;
}

int main(int argc, char** argv) {
    FILE* f = fopen(argc > 1 ? argv[1] : "vectors.txt", "r");
    if (!f) { perror("vectors"); return 2; }
    char kind[8], a[8192], b[8192], c[512];
    int expect, total = 0, failed = 0;
    while (fscanf(f, "%7s", kind) == 1) {
        total++;
        if (!strcmp(kind, "sha")) {
            if (fscanf(f, "%8191s %8191s", a, b) != 2) return 2;
            auto m = unhex(a), want = unhex(b);
            uint8_t got[64];
            crypto::sha512(m.data(), m.size(), got);
            if (memcmp(got, want.data(), 64)) { failed++; printf("FAIL sha512 len=%zu\n", m.size()); }
        } else {
            char pkh[80];
            if (fscanf(f, "%79s %8191s %511s %d", pkh, a, c, &expect) != 4) return 2;
            auto pk = unhex(pkh), m = unhex(a), sig = unhex(c);
            bool ok = crypto::ed25519_verify(sig.data(), m.data(), m.size(), pk.data());
            if (ok != (bool)expect) { failed++; printf("FAIL ed25519 #%d expected %d got %d\n", total, expect, ok); }
        }
    }
    printf("%d/%d crypto vectors passed\n", total - failed, total);
    return failed ? 1 : 0;
}
