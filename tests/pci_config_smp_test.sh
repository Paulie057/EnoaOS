#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Host regression: run the real PCI driver with a simulated shared CF8 latch.
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/kernel/"{drivers,lib,arch/x86_64} "$tmp/common"
cp kernel/drivers/pci.{cpp,h} "$tmp/kernel/drivers/"
cp kernel/lib/spinlock.h "$tmp/kernel/lib/"
cp common/pci_{config,caps}.h "$tmp/common/"
cat > "$tmp/kernel/arch/x86_64/cpu.h" <<'EOF'
#pragma once
#include <stdint.h>
namespace cpu {
void outl(uint16_t port, uint32_t value);
uint32_t inl(uint16_t port);
void outw(uint16_t port, uint16_t value);
}
EOF
cat > "$tmp/test.cpp" <<'EOF'
#include "kernel/drivers/pci.h"
#include <atomic>
#include <cassert>
#include <cstdio>
#include <thread>

namespace {
std::atomic<uint32_t> latch{0};
std::atomic<uint32_t> regs[8][64]{};
thread_local uint32_t expected = 0;
std::atomic<unsigned> ready{0};
std::atomic<bool> go{false};

std::atomic<uint32_t>& selected() {
    const uint32_t a = latch.load();
    assert(a == expected); // another CPU must not steal our address selection
    assert((a & 0x80000000u) != 0);
    return regs[(a >> 11) & 7][(a & 0xfc) / 4];
}
}
namespace cpu {
void outl(uint16_t port, uint32_t value) {
    if (port == 0xcf8) {
        expected = value;
        latch.store(value);
        std::this_thread::yield(); // deliberately widen the race window
    } else {
        assert(port == 0xcfc);
        selected().store(value);
    }
}
uint32_t inl(uint16_t port) {
    assert(port == 0xcfc);
    return selected().load();
}
void outw(uint16_t port, uint16_t value) {
    assert(port == 0xcfc || port == 0xcfe);
    auto& reg = selected();
    unsigned shift = (port - 0xcfc) * 8;
    uint32_t mask = 0xffffu << shift;
    reg.store((reg.load() & ~mask) | (uint32_t(value) << shift));
}
}

int main() {
    std::thread workers[8];
    for (unsigned i = 0; i < 8; ++i) {
        workers[i] = std::thread([i] {
            pci::Device d{};
            d.slot = uint8_t(i);
            ++ready;
            while (!go.load()) std::this_thread::yield();
            for (unsigned j = 0; j < 2000; ++j) {
                uint32_t value = (i << 24) | j;
                pci::write32(d, 0x40, value);
                assert(pci::read32(d, 0x40) == value);
                pci::write16(d, 0x42, uint16_t(i + 0x1234));
                assert(pci::read16(d, 0x42) == i + 0x1234);
                assert(pci::read16(d, 0x40) == j);
                pci::write32(d, 4, 0xa5a50001u);
                pci::enable_bus_master(d);
                assert(pci::read32(d, 4) == 0xa5a50007u);
                pci::write32(d, 0x10, 0x12345004u);
                pci::write32(d, 0x14, i + 1);
                assert(pci::bar_address(d, 0) ==
                       ((uint64_t(i + 1) << 32) | 0x12345000u));
            }
        });
    }
    while (ready.load() != 8) std::this_thread::yield();
    go.store(true);
    for (auto& worker : workers) worker.join();
    std::puts("PCI configuration SMP regression passed");
}
EOF
"${CXX:-clang++}" -std=c++20 -O2 -Wall -Wextra -pthread -DENOA_HOST_TEST \
    "$tmp/kernel/drivers/pci.cpp" "$tmp/test.cpp" -o "$tmp/test"
"$tmp/test"
