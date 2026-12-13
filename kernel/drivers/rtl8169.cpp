// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
//
// Realtek RTL8169 / RTL8168 / RTL8111 / RTL8101 family (the onboard Ethernet
// of most AMD and many Intel desktop boards and laptops). C+ mode descriptor
// rings, polled. QEMU has no model of these chips in our test matrix; physical
// validation remains outstanding.
#include "rtl8169.h"
#include "../../common/network_pci.h"
#include "../../common/ethernet_dma.h"
#include "pci.h"
#include "../lib/string.h"
#include "../mm/pmm.h"
#include "../mm/vmm.h"
#include "../sched/timer.h"

namespace {

enum : uint32_t {
    IDR0 = 0x00, TNPDS = 0x20, CR = 0x37, TPPOLL = 0x38, IMR = 0x3C, ISR = 0x3E,
    TCR = 0x40, RCR = 0x44, CR9346 = 0x50, PHYSTATUS = 0x6C, RMS = 0xDA, CPCR = 0xE0, RDSAR = 0xE4, MTPS = 0xEC,
};
enum : uint32_t { OWN = 1u << 31, EOR = 1u << 30, FS = 1u << 29, LS = 1u << 28, RX_RES = 1u << 21 };

struct Desc { uint32_t opts1, opts2; uint64_t addr; };
static_assert(sizeof(Desc) == 16);

constexpr unsigned RX_COUNT = 64, TX_COUNT = 32, BUF = 2048;

volatile uint8_t* regs;
volatile Desc* rx;
volatile Desc* tx;
uint64_t rx_buf, tx_buf;
unsigned next_rx, next_tx;
bool ready;
const char* name = "Realtek RTL8169";

uint8_t r8(uint32_t o) { return regs[o]; }
uint16_t r16(uint32_t o) { return *(volatile uint16_t*)(regs + o); }
void w8(uint32_t o, uint8_t v) { regs[o] = v; }
void w16(uint32_t o, uint16_t v) { *(volatile uint16_t*)(regs + o) = v; }
void w32(uint32_t o, uint32_t v) { *(volatile uint32_t*)(regs + o) = v; }
void barrier() { asm volatile("mfence" ::: "memory"); }

void delay_ms(uint64_t ms) {
    uint64_t end = timer::uptime_ms() + ms + 10;
    while (timer::uptime_ms() < end) asm volatile("pause");
}

struct Id { uint16_t id; const char* name; };
const Id IDS[] = {
    {0x8168, "Realtek RTL8111/8168"}, {0x8161, "Realtek RTL8111/8168 (8161)"}, {0x8169, "Realtek RTL8169"},
    {0x8167, "Realtek RTL8169SC"}, {0x8136, "Realtek RTL8101/8102/8103"}
};

}

bool rtl8169::init(uint8_t mac[6]) {
    if(ready)return false;
    const pci::Device* nic = nullptr;
    for (int i = 0; i < pci::count() && !nic; i++) {
        const auto& d = pci::get(i);
        if (d.vendor != 0x10EC || d.class_code != 2 || d.subclass != 0) continue;
        for (const auto& m : IDS) if (m.id == d.device) { nic = &d; name = m.name; break; }
    }
    if(!nic||(nic->header_type&0x7f))return false;
    uint64_t bar=0;
    for(int b=0;b<6;b++){
        uint32_t raw=pci::read32(*nic,uint8_t(0x10+4*b));
        if(raw==0xffffffffu)break;
        bool wide=!(raw&1)&&((raw>>1)&3)==2;
        if(b>=1&&(!wide||b<5)){
            uint64_t candidate=pci::bar_address(*nic,b);
            if(ethernet_dma::mmio(raw,candidate,0x100)){bar=candidate;break;}
        }
        if(wide)++b;
    }
    if(!bar)return false;
    uint16_t old=pci::read16(*nic,4);
    pci::write16(*nic,4,(old|2)&~4u);
    auto reject=[&](){pci::write16(*nic,4,old&~4u);regs=nullptr;return false;};
    if(pci::read16(*nic,4)&4)return reject();
    regs = (volatile uint8_t*)vmm::map_mmio(bar, 0x100);

    if(r8(CR)==0xff)return reject();
    w16(IMR, 0);
    w8(CR, 0x10);                                               // software reset
    for (int i = 0; i < 100 && (r8(CR) & 0x10); i++) delay_ms(1);
    if(r8(CR)&0x10)return reject();
    for (int i = 0; i < 6; i++) mac[i] = r8(IDR0 + i);
    if(!ethernet_dma::valid_mac(mac))return reject();

    uint64_t ring = pmm::alloc_page();                          // rx descriptors 0x000, tx 0x400 (256-byte aligned)
    rx_buf = pmm::alloc_pages(RX_COUNT * BUF / 4096);
    tx_buf = pmm::alloc_pages(TX_COUNT * BUF / 4096);
    if(!ethernet_dma::allocation(ring,1)||!ethernet_dma::allocation(rx_buf,RX_COUNT*BUF/4096)||
       !ethernet_dma::allocation(tx_buf,TX_COUNT*BUF/4096)){
        if(ring)pmm::free_page(ring);
        if(rx_buf)pmm::free_pages(rx_buf,RX_COUNT*BUF/4096);
        if(tx_buf)pmm::free_pages(tx_buf,TX_COUNT*BUF/4096);
        rx_buf=tx_buf=0;return reject();
    }
    rx = (volatile Desc*)pmm::phys_to_virt(ring);
    tx = (volatile Desc*)pmm::phys_to_virt(ring + 0x400);
    for (unsigned i = 0; i < RX_COUNT; i++) {
        rx[i].addr = rx_buf + i * BUF;
        rx[i].opts2 = 0;
        rx[i].opts1 = OWN | (i == RX_COUNT - 1 ? EOR : 0) | BUF;
    }
    for (unsigned i = 0; i < TX_COUNT; i++) {
        tx[i].addr = tx_buf + i * BUF;
        tx[i].opts2 = 0;
        tx[i].opts1 = i == TX_COUNT - 1 ? EOR : 0;
    }
    barrier();

    w8(CR9346, 0xC0);                                           // unlock configuration registers
    w16(CPCR, (uint16_t)(r16(CPCR) | (1 << 3)));                // PCI multiple read/write
    w16(RMS, BUF - 1);
    w8(MTPS, 0x3B);                                             // max tx packet 0x3B * 128 bytes
    w32(TNPDS, (uint32_t)(ring + 0x400)); w32(TNPDS + 4, (uint32_t)((ring + 0x400) >> 32));
    w32(RDSAR, (uint32_t)ring); w32(RDSAR + 4, (uint32_t)(ring >> 32));
    pci::enable_bus_master(*nic);
    if(!(pci::read16(*nic,4)&4)){w8(CR9346,0);return reject();}
    w8(CR, 0x0C);                                               // receiver + transmitter on
    w32(TCR, (3u << 24) | (7u << 8));                           // standard IFG, unlimited DMA burst
    w32(RCR, (7u << 13) | (7u << 8) | 0x0E);                    // no FIFO threshold, unlimited DMA; phys/multi/broadcast
    w8(CR9346, 0x00);
    w16(ISR, 0xFFFF);
    next_rx = next_tx = 0;ready=true;
    return true;
}

bool rtl8169::link_up() { return ready&&regs&&network_pci::realtek_link(r8(PHYSTATUS)); }

const char* rtl8169::model() { return name; }

bool rtl8169::transmit(const uint8_t* frame, unsigned bytes) {
    if(!ready||!regs||!ethernet_dma::frame(frame,bytes,1514))return false;
    volatile Desc& d = tx[next_tx];
    if (d.opts1 & OWN) return false;                            // ring full
    uint64_t address=tx_buf+next_tx*BUF;
    if(d.addr!=address)return false;
    memcpy(pmm::phys_to_virt(address),frame,bytes);
    unsigned len = bytes < 60 ? 60 : bytes;                     // pad short frames
    if (len > bytes) memset((uint8_t*)pmm::phys_to_virt(address) + bytes, 0, len - bytes);
    barrier();
    d.opts1 = OWN | FS | LS | (next_tx == TX_COUNT - 1 ? EOR : 0) | len;
    barrier();
    next_tx = (next_tx + 1) % TX_COUNT;
    w8(TPPOLL, 0x40);                                           // normal priority queue
    return true;
}

void rtl8169::receive(void (*consume)(const uint8_t*, unsigned)) {
    if(!ready||!regs||!consume)return;
    for (unsigned budget = 0; budget < RX_COUNT; budget++) {
        volatile Desc& d = rx[next_rx];
        uint32_t o = d.opts1;
        if (o & OWN) break;
        barrier();
        unsigned len=ethernet_dma::realtek_payload(o,BUF);
        uint64_t address=rx_buf+next_rx*BUF;
        if(len&&d.addr==address)consume((const uint8_t*)pmm::phys_to_virt(address),len);
        d.addr=address;
        d.opts2 = 0;
        barrier();
        d.opts1 = OWN | (next_rx == RX_COUNT - 1 ? EOR : 0) | BUF;
        next_rx = (next_rx + 1) % RX_COUNT;
    }
    w16(ISR, 0xFFFF);
}
