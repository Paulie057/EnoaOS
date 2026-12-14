// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
#include "e1000.h"
#include "../../common/network_pci.h"
#include "../../common/ethernet_dma.h"
#include "pci.h"
#include "../lib/string.h"
#include "../mm/pmm.h"
#include "../mm/vmm.h"
#include "../sched/sched.h"
#include "../sched/timer.h"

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
uint64_t packet_base;
bool ready;
bool fragmented;
const char* name = "Intel PRO/1000";

// Intel gigabit controllers that keep the 8254x legacy descriptor interface:
// 8254x (VMs), 82574L, and the PCH LAN parts (I217/I218/I219) in most Intel
// desktops and laptops since 2013.
struct Model { uint16_t id; const char* name; bool pch; };
const Model MODELS[] = {
    {0x100e, "Intel PRO/1000 MT Desktop (82540EM)", false}, {0x100f, "Intel 82545EM", false},
    {0x1004, "Intel 82543GC", false}, {0x100c, "Intel 82544GC", false}, {0x1015, "Intel 82540EM (LOM)", false},
    {0x10d3, "Intel 82574L", false}, {0x10f6, "Intel 82574LA", false}, {0x150c, "Intel 82583V", false},
    {0x153a, "Intel I217-LM", true}, {0x153b, "Intel I217-V", true},
    {0x155a, "Intel I218-LM", true}, {0x1559, "Intel I218-V", true}, {0x15a0, "Intel I218-LM", true},
    {0x15a1, "Intel I218-V", true}, {0x15a2, "Intel I218-LM", true}, {0x15a3, "Intel I218-V", true},
    {0x156f, "Intel I219-LM", true}, {0x1570, "Intel I219-V", true}, {0x15b7, "Intel I219-LM", true},
    {0x15b8, "Intel I219-V", true}, {0x15b9, "Intel I219-LM", true}, {0x15d6, "Intel I219-V", true},
    {0x15d7, "Intel I219-LM", true}, {0x15d8, "Intel I219-V", true}, {0x15e3, "Intel I219-LM", true},
    {0x15bb, "Intel I219-LM", true}, {0x15bc, "Intel I219-V", true}, {0x15bd, "Intel I219-LM", true},
    {0x15be, "Intel I219-V", true}, {0x15df, "Intel I219-LM", true}, {0x15e0, "Intel I219-V", true},
    {0x15e1, "Intel I219-LM", true}, {0x15e2, "Intel I219-V", true}, {0x0d4e, "Intel I219-LM", true},
    {0x0d4f, "Intel I219-V", true}, {0x0d4c, "Intel I219-LM", true}, {0x0d4d, "Intel I219-V", true},
    {0x0d53, "Intel I219-LM", true}, {0x0d55, "Intel I219-V", true}, {0x15fb, "Intel I219-LM", true},
    {0x15fc, "Intel I219-V", true}, {0x15f9, "Intel I219-LM", true}, {0x15fa, "Intel I219-V", true},
    {0x15f4, "Intel I219-LM", true}, {0x15f5, "Intel I219-V", true}, {0x1a1c, "Intel I219-LM", true},
    {0x1a1d, "Intel I219-V", true}, {0x1a1e, "Intel I219-LM", true}, {0x1a1f, "Intel I219-V", true},
    {0x0dc5, "Intel I219-LM", true}, {0x0dc6, "Intel I219-V", true}, {0x0dc7, "Intel I219-LM", true},
    {0x0dc8, "Intel I219-V", true}, {0x550a, "Intel I219-LM", true}, {0x550b, "Intel I219-V", true},
    {0x550c, "Intel I219-LM", true}, {0x550d, "Intel I219-V", true}, {0x57a0, "Intel I219-LM", true},
    {0x57a1, "Intel I219-V", true},
};

void delay_ms(uint64_t ms) {                  // tick based: also valid before the scheduler runs
    uint64_t end = timer::uptime_ms() + ms + 10;
    while (timer::uptime_ms() < end) asm volatile("pause");
}
uint32_t read(Reg reg) { return regs[reg/4]; }
void write(Reg reg,uint32_t value) { regs[reg/4]=value; }
void barrier() { asm volatile("mfence" ::: "memory"); }
}

bool e1000::init(uint8_t mac[6]) {
    const pci::Device* nic=nullptr;
    const Model* found=nullptr;
    for(int i=0;i<pci::count() && !nic;++i) {
        const auto& d=pci::get(i);
        if(d.vendor!=0x8086 || d.class_code!=2 || d.subclass!=0) continue;
        for(const auto& m:MODELS) if(m.id==d.device) { nic=&d; found=&m; break; }
    }
    if(ready)return false;
    if(!nic)return false;
    name=found->name;
    auto bar=pci::bar_address(*nic,0);
    if(!ethernet_dma::mmio(pci::read32(*nic,0x10),bar,0x20000))return false;
    uint16_t old=pci::read16(*nic,4);
    // Do not allow firmware DMA to run during reset and allocation.
    pci::write16(*nic,4,(old|2)&~4u);
    auto reject=[&](){pci::write16(*nic,4,old&~4u);regs=nullptr;return false;};
    if(pci::read16(*nic,4)&4)return reject();
    regs=static_cast<volatile uint32_t*>(vmm::map_mmio(bar,0x20000));
    if(read(STATUS)==0xffffffffu||read(CTRL)==0xffffffffu)return reject();
    write(IMC,~0u); write(RCTL,0); write(TCTL,0);
    delay_ms(10);
    write(CTRL,read(CTRL)|(1u<<26));
    delay_ms(found->pch?50:20);                 // PCH parts reload the NVM after a reset
    for(int i=0;i<100 && (read(CTRL)&(1u<<26));i++) delay_ms(1);
    if(read(CTRL)&(1u<<26))return reject();
    write(IMC,~0u);
    if(found->pch) {
        // Keep the PHY powered and out of the ultra-low-power state the
        // firmware may leave it in, and let it renegotiate the link.
        constexpr Reg CTRL_EXT=Reg(0x18), FWSM=Reg(0x5b54);
        (void)FWSM;
        write(CTRL_EXT,read(CTRL_EXT)&~(1u<<20));            // PHYPDEN off
        write(CTRL,(read(CTRL)|(1u<<6))&~((1u<<3)|(1u<<31)));// SLU, clear LRST and PHY_RST
    }
    uint32_t low=read(RAL), high=read(RAH);
    if(!(high&(1u<<31)))return reject();
    for(unsigned i=0;i<6;i++) mac[i]=uint8_t(i<4?low>>(8*i):high>>(8*(i-4)));

    if(!ethernet_dma::valid_mac(mac))return reject();

    // One descriptor page followed by disjoint, permanently DMA-owned packet buffers.
    constexpr unsigned pages=1+2*count*buffer_size/4096;
    uint64_t phys=pmm::alloc_pages(pages);
    if(!ethernet_dma::allocation(phys,pages)){if(phys)pmm::free_pages(phys,pages);return reject();}
    uint64_t tx_base=phys+count*sizeof(Rx), buffers=phys+4096;
    packet_base=buffers;next_rx=next_tx=0;fragmented=false;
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
    pci::enable_bus_master(*nic);
    if(!(pci::read16(*nic,4)&4))return reject(); // buffers retained after publication
    write(TCTL,(1<<1)|(1<<3)|(15<<4)|(64<<12));
    write(RCTL,(1<<1)|(1<<15)|(1<<26)); // Broadcast, 2048-byte buffers, strip CRC.
    ready=true;
    return true;
}

bool e1000::link_up() { return ready&&regs&&network_pci::intel_link(read(STATUS)); }

const char* e1000::model() { return name; }

bool e1000::transmit(const uint8_t* frame,unsigned bytes) {
    if(!ready||!ethernet_dma::frame(frame,bytes,1518))return false;
    auto& d=tx[next_tx];
    if(!(d.status&1))return false;
    uint64_t address=packet_base+(count+next_tx)*buffer_size;
    if(d.address!=address)return false;
    memcpy(pmm::phys_to_virt(address),frame,bytes);
    d.length=bytes; d.command=0x0b; d.status=0; // EOP, insert FCS, report status.
    barrier();
    next_tx=(next_tx+1)%count;
    write(TDT,next_tx);
    return true;
}

void e1000::receive(void (*consume)(const uint8_t*,unsigned)) {
    if(!ready||!consume)return;
    for(unsigned budget=0;budget<count;budget++) {
        auto& d=rx[next_rx];
        if(!(d.status&1)) break;
        barrier();
        bool last=d.status&2;
        uint64_t address=packet_base+next_rx*buffer_size;
        if(last&&!fragmented&&!d.errors&&d.address==address&&d.length>=14&&d.length<=1518)
            consume(static_cast<const uint8_t*>(pmm::phys_to_virt(address)),d.length);
        d.address=address;
        fragmented=!last;
        d.status=0;
        barrier(); write(RDT,next_rx);
        next_rx=(next_rx+1)%count;
    }
}
