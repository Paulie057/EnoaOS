// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
//
// AMD PCnet driver: 32-bit I/O (DWIO), software style 2 descriptors, polled.
// Reference: AMD Am79C973/Am79C975 PCnet-FAST III data sheet.
#include "pcnet.h"
#include "pci.h"
#include "../arch/x86_64/cpu.h"
#include "../lib/string.h"
#include "../mm/pmm.h"
#include "../sched/sched.h"

namespace {

constexpr unsigned RX_COUNT = 32, TX_COUNT = 16, BUF = 1536;   // power of two ring sizes
constexpr unsigned RX_LOG2 = 5, TX_LOG2 = 4;
constexpr uint32_t OWN = 1u << 31, ERR = 1u << 30, STP = 1u << 25, ENP = 1u << 24;

struct Desc { uint32_t addr; uint32_t flags; uint32_t misc; uint32_t user; };   // SWSTYLE 2
struct [[gnu::packed]] InitBlock {
    uint16_t mode;
    uint8_t  rlen, tlen;           // log2(count) << 4
    uint8_t  mac[6];
    uint16_t reserved;
    uint8_t  ladrf[8];
    uint32_t rx_ring, tx_ring;
};
static_assert(sizeof(Desc) == 16 && sizeof(InitBlock) == 28, "pcnet layout");

uint16_t io;
volatile Desc* rx;
volatile Desc* tx;
uint64_t rx_buf_phys, tx_buf_phys;
unsigned next_rx, next_tx;
bool up;
const char* model_name = "AMD PCnet";

// DWIO register window: RDP 0x10, RAP 0x14, RESET 0x18, BDP 0x1C
void     rap(uint32_t r)               { cpu::outl(io + 0x14, r); }
uint32_t csr_read(uint32_t r)          { rap(r); return cpu::inl(io + 0x10); }
void     csr_write(uint32_t r, uint32_t v) { rap(r); cpu::outl(io + 0x10, v); }
uint32_t bcr_read(uint32_t r)          { rap(r); return cpu::inl(io + 0x1C); }
void     bcr_write(uint32_t r, uint32_t v) { rap(r); cpu::outl(io + 0x1C, v); }

inline uint32_t bcnt(unsigned len) { return 0xF000u | ((0u - len) & 0x0FFFu); }   // ONES + two's complement
void barrier() { asm volatile("mfence" ::: "memory"); }

}

namespace pcnet {

const char* model() { return model_name; }

bool init(uint8_t mac[6]) {
    const pci::Device* dev = nullptr;
    for (int i = 0; i < pci::count(); i++) {
        auto& d = pci::get(i);
        if (d.vendor == 0x1022 && d.device == 0x2000) { dev = &d; break; }
    }
    if (!dev) return false;
    uint32_t bar0 = pci::read32(*dev, 0x10);
    if (!(bar0 & 1)) return false;                       // needs the I/O BAR
    io = (uint16_t)(bar0 & ~3u);
    pci::write16(*dev, 0x04, pci::read16(*dev, 0x04) | 0x5);   // I/O space + bus master

    // reset (16-bit then 32-bit reset register), then switch to 32-bit I/O
    cpu::inw(io + 0x14);
    cpu::inl(io + 0x18);
    sched::sleep_ms(2);
    cpu::outl(io + 0x10, 0);

    for (int i = 0; i < 6; i++) mac[i] = cpu::inb(io + i);   // APROM
    uint32_t chip = csr_read(88) | (csr_read(89) << 16);
    uint32_t part = (chip >> 12) & 0xFFFF;
    model_name = part == 0x2625 ? "AMD PCnet-FAST III (Am79C973)" :
                 part == 0x2621 ? "AMD PCnet-PCI II (Am79C970A)" : "AMD PCnet";

    bcr_write(20, (bcr_read(20) & ~0xFFu) | 2);          // SWSTYLE 2: 32-bit structures

    // one page for init block + rings, then packet buffers (all below 4 GiB: allocator is first-fit from low memory)
    uint64_t page = pmm::alloc_page();
    rx_buf_phys = pmm::alloc_pages((RX_COUNT * BUF + 4095) / 4096);
    tx_buf_phys = pmm::alloc_pages((TX_COUNT * BUF + 4095) / 4096);
    if (!page || !rx_buf_phys || !tx_buf_phys || (rx_buf_phys + RX_COUNT * BUF) >> 32 || (tx_buf_phys + TX_COUNT * BUF) >> 32 || page >> 32)
        return false;
    auto* base = (uint8_t*)pmm::phys_to_virt(page);
    auto* ib = (InitBlock*)base;
    rx = (volatile Desc*)(base + 64);
    tx = (volatile Desc*)(base + 64 + RX_COUNT * sizeof(Desc));
    for (unsigned i = 0; i < RX_COUNT; i++) {
        rx[i].addr = (uint32_t)(rx_buf_phys + i * BUF);
        rx[i].misc = 0;
        rx[i].flags = OWN | bcnt(BUF);
    }
    for (unsigned i = 0; i < TX_COUNT; i++) {
        tx[i].addr = (uint32_t)(tx_buf_phys + i * BUF);
        tx[i].flags = 0;
        tx[i].misc = 0;
    }
    memset(ib, 0, sizeof(*ib));
    ib->rlen = RX_LOG2 << 4;
    ib->tlen = TX_LOG2 << 4;
    memcpy(ib->mac, mac, 6);
    ib->rx_ring = (uint32_t)(page + 64);
    ib->tx_ring = (uint32_t)(page + 64 + RX_COUNT * sizeof(Desc));
    barrier();

    csr_write(1, (uint32_t)page & 0xFFFF);
    csr_write(2, (uint32_t)page >> 16);
    csr_write(3, (1 << 8) | (1 << 9) | (1 << 10) | (1 << 12) | (1 << 13) | (1 << 14));   // mask all interrupt sources
    csr_write(4, csr_read(4) | (1 << 11));               // APAD_XMT: pad short frames
    csr_write(0, 1);                                      // INIT
    for (int i = 0; i < 200 && !(csr_read(0) & (1 << 8)); i++) sched::sleep_ms(1);   // IDON
    if (!(csr_read(0) & (1 << 8))) return false;
    csr_write(0, (1 << 8) | 2);                           // clear IDON, STRT
    up = true;
    return true;
}

bool link_up() {
    if (!up) return false;
    // BCR4 bit 15 (LEDOUT of the link status LED) reports link on real chips; emulators keep it set
    uint32_t led = bcr_read(4);
    return (led & 0x8000) || !(led & 0x00C0);
}

bool transmit(const uint8_t* frame, unsigned bytes) {
    if (!up || bytes > BUF || bytes < 14) return false;
    volatile Desc& d = tx[next_tx];
    if (d.flags & OWN) return false;                      // ring full
    memcpy(pmm::phys_to_virt(tx_buf_phys + next_tx * BUF), frame, bytes);
    d.misc = 0;
    barrier();
    d.flags = OWN | STP | ENP | bcnt(bytes);
    barrier();
    next_tx = (next_tx + 1) % TX_COUNT;
    csr_write(0, (1 << 3) | 2);                           // TDMD: transmit now (keep STRT)
    return true;
}

void receive(void (*consume)(const uint8_t*, unsigned)) {
    if (!up) return;
    for (unsigned budget = 0; budget < RX_COUNT; budget++) {
        volatile Desc& d = rx[next_rx];
        uint32_t flags = d.flags;
        if (flags & OWN) break;
        barrier();
        if (!(flags & ERR) && (flags & STP) && (flags & ENP)) {
            unsigned len = d.misc & 0x0FFF;               // includes the 4-byte FCS
            if (len >= 18 && len <= BUF) consume((const uint8_t*)pmm::phys_to_virt(rx_buf_phys + next_rx * BUF), len - 4);
        }
        d.misc = 0;
        barrier();
        d.flags = OWN | bcnt(BUF);
        next_rx = (next_rx + 1) % RX_COUNT;
    }
    uint32_t csr0 = csr_read(0);
    if (csr0 & 0x5F00) csr_write(0, (csr0 & 0x5F00) | 2);    // acknowledge status bits, keep running
}

}
