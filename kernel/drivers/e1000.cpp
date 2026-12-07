// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
#include "e1000.h"
#include "pci.h"
#include "../lib/string.h"
#include "../mm/pmm.h"
#include "../mm/vmm.h"
#include "../sched/sched.h"

namespace {
constexpr unsigned count = 32, buffer_size = 2048;
enum Reg { CTRL=0, STATUS=8, IMC=0xd8, RCTL=0x100, TCTL=0x400, TIPG=0x410,
           RDBAL=0x2800, RDBAH=0x2804, RDLEN=0x2808, RDH=0x2810, RDT=0x2818,
           TDBAL=0x3800, TDBAH=0x3804, TDLEN=0x3808, TDH=0x3810, TDT=0x3818,
           RAL=0x5400, RAH=0x5404 };
struct Rx { uint64_t address; uint16_t length, checksum; uint8_t status, errors; uint16_t special; };
struct Tx { uint64_t address; uint16_t length; uint8_t cso, command, status, css; uint16_t special; };
static_assert(sizeof(Rx)==16 && sizeof(Tx)==16);
volatile uint32_t* regs;
volatile Rx* rx;
volatile Tx* tx;
unsigned next_rx, next_tx;
bool fragmented;
uint32_t read(Reg reg) { return regs[reg/4]; }
void write(Reg reg,uint32_t value) { regs[reg/4]=value; }
void barrier() { asm volatile("mfence" ::: "memory"); }
}

bool e1000::init(uint8_t mac[6]) {
    const pci::Device* nic=nullptr;
    for(int i=0;i<pci::count();++i) {
        const auto& d=pci::get(i);
        if(d.vendor==0x8086 && d.device==0x100e && d.class_code==2) { nic=&d; break; }
    }
    if(!nic || (pci::read32(*nic,0x10)&1)) return false;
    auto bar=pci::bar_address(*nic,0);
    if(!bar) return false;
    pci::enable_bus_master(*nic);
    regs=static_cast<volatile uint32_t*>(vmm::map_mmio(bar,0x6000));
    write(IMC,~0u); write(RCTL,0); write(TCTL,0);
    write(CTRL,read(CTRL)|(1u<<26));
    sched::sleep_ms(20);
    if(read(CTRL)&(1u<<26)) return false;
    write(IMC,~0u);
    uint32_t low=read(RAL), high=read(RAH);
    if(!(high&(1u<<31)) || !(low|(high&0xffff))) return false;
    for(unsigned i=0;i<6;i++) mac[i]=uint8_t(i<4?low>>(8*i):high>>(8*(i-4)));

    // One descriptor page followed by disjoint, permanently DMA-owned packet buffers.
    uint64_t phys=pmm::alloc_pages(1+2*count*buffer_size/4096);
    if(!phys) return false;
    uint64_t tx_base=phys+count*sizeof(Rx), buffers=phys+4096;
    rx=static_cast<volatile Rx*>(pmm::phys_to_virt(phys));
    tx=static_cast<volatile Tx*>(pmm::phys_to_virt(tx_base));
    for(unsigned i=0;i<count;i++) {
        rx[i].address=buffers+i*buffer_size;
        tx[i].address=buffers+(count+i)*buffer_size;
        tx[i].status=1;
    }
    barrier();
    write(RDBAL,uint32_t(phys)); write(RDBAH,phys>>32); write(RDLEN,count*sizeof(Rx));
    write(RDH,0); write(RDT,count-1);
    write(TDBAL,uint32_t(tx_base)); write(TDBAH,tx_base>>32); write(TDLEN,count*sizeof(Tx));
    write(TDH,0); write(TDT,0);
    write(TIPG,10|(8<<10)|(6<<20));
    write(CTRL,read(CTRL)|(1<<6)); // Set link up, retain PHY auto-negotiation.
    write(TCTL,(1<<1)|(1<<3)|(15<<4)|(64<<12));
    write(RCTL,(1<<1)|(1<<15)|(1<<26)); // Broadcast, 2048-byte buffers, strip CRC.
    return true;
}

bool e1000::link_up() { return regs && (read(STATUS)&2); }

bool e1000::transmit(const uint8_t* frame,unsigned bytes) {
    auto& d=tx[next_tx];
    if(bytes>1518 || !(d.status&1)) return false;
    memcpy(pmm::phys_to_virt(d.address),frame,bytes);
    d.length=bytes; d.command=0x0b; d.status=0; // EOP, insert FCS, report status.
    barrier();
    next_tx=(next_tx+1)%count;
    write(TDT,next_tx);
    return true;
}

void e1000::receive(void (*consume)(const uint8_t*,unsigned)) {
    for(unsigned budget=0;budget<count;budget++) {
        auto& d=rx[next_rx];
        if(!(d.status&1)) break;
        barrier();
        bool last=d.status&2;
        if(last && !fragmented && !d.errors && d.length>=14 && d.length<=1518)
            consume(static_cast<const uint8_t*>(pmm::phys_to_virt(d.address)),d.length);
        fragmented=!last;
        d.status=0;
        barrier(); write(RDT,next_rx);
        next_rx=(next_rx+1)%count;
    }
}
