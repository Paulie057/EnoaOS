// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "ahci.h"
#include "block.h"
#include "pci.h"
#include "../arch/x86_64/cpu.h"
#include "../lib/mutex.h"
#include "../lib/print.h"
#include "../lib/string.h"
#include "../mm/pmm.h"
#include "../mm/vmm.h"
#include "../sched/timer.h"

namespace {

// ---- HBA registers ----
enum : uint32_t { HBA_CAP = 0x00, HBA_GHC = 0x04, HBA_IS = 0x08, HBA_PI = 0x0C, HBA_CAP2 = 0x24, HBA_BOHC = 0x28 };
enum : uint32_t { P_CLB = 0x00, P_CLBU = 0x04, P_FB = 0x08, P_FBU = 0x0C, P_IS = 0x10, P_IE = 0x14, P_CMD = 0x18,
                  P_TFD = 0x20, P_SIG = 0x24, P_SSTS = 0x28, P_SCTL = 0x2C, P_SERR = 0x30, P_CI = 0x38 };
enum : uint32_t { CMD_ST = 1 << 0, CMD_SUD = 1 << 1, CMD_POD = 1 << 2, CMD_FRE = 1 << 4, CMD_FR = 1 << 14, CMD_CR = 1 << 15 };
constexpr uint32_t TFD_BSY = 0x80, TFD_DRQ = 0x08, TFD_ERR = 0x01;
constexpr uint32_t IS_TFES = 1u << 30;

constexpr uint8_t ATA_READ_DMA_EXT = 0x25, ATA_WRITE_DMA_EXT = 0x35, ATA_IDENTIFY = 0xEC;
constexpr uint32_t BOUNCE_PAGES = 32;                     // 128 KiB per command
constexpr uint32_t MAX_SECTORS  = BOUNCE_PAGES * 4096 / 512;

struct CmdHeader {
    uint16_t flags;          // cfl[4:0], a, w, p, r, b, c, pmp
    uint16_t prdtl;
    uint32_t prdbc;
    uint32_t ctba, ctbau;
    uint32_t reserved[4];
};
struct Prdt { uint32_t dba, dbau, reserved, dbc; };
struct CmdTable {
    uint8_t cfis[64];
    uint8_t acmd[16];
    uint8_t reserved[48];
    Prdt    prdt[1];
};

struct Port {
    volatile uint8_t* regs;
    uint64_t mem_phys;       // CL (0x000) + FIS (0x400) + cmd table (0x800)
    uint64_t bounce_phys;
    Mutex    lock;
    bool failed;
    BlockDevice dev;
};

volatile uint8_t* hba;
Port* ports[32];
int disk_count;

inline uint32_t rd(volatile uint8_t* base, uint32_t off)             { return *(volatile uint32_t*)(base + off); }
inline void     wr(volatile uint8_t* base, uint32_t off, uint32_t v) { *(volatile uint32_t*)(base + off) = v; }

bool wait_clear(volatile uint8_t* base, uint32_t off, uint32_t mask, uint32_t spins = 10000000) {
    while (spins--) { if (!(rd(base, off) & mask)) return true; cpu::pause(); }
    return false;
}

bool stop(Port* p) {
    wr(p->regs,P_CMD,rd(p->regs,P_CMD)&~CMD_ST);
    if(!wait_clear(p->regs,P_CMD,CMD_CR))return false;
    wr(p->regs,P_CMD,rd(p->regs,P_CMD)&~CMD_FRE);
    return wait_clear(p->regs,P_CMD,CMD_FR);
}
// Once DMA has been pointed at these pages, release only after both engines
// stop. On failure retain the allocation until reboot, never recycle it.
void abandon(Port* p){
    if(!stop(p)){
        kprintf("  ahci: DMA stop timeout; buffers retained\n");
        p->failed=true;return;
    }
    if(p->bounce_phys)pmm::free_pages(p->bounce_phys,BOUNCE_PAGES);
    pmm::free_page(p->mem_phys);delete p;
}

void start(Port* p) {
    wait_clear(p->regs, P_CMD, CMD_CR);
    wr(p->regs, P_CMD, rd(p->regs, P_CMD) | CMD_FRE | CMD_SUD | CMD_POD);
    wr(p->regs, P_CMD, rd(p->regs, P_CMD) | CMD_ST);
}

// Issues one command on slot 0 and polls for completion. Caller holds p->lock.
bool issue(Port* p, uint8_t command, uint64_t lba, uint32_t count, uint32_t bytes, bool write) {
    auto* hdr = (CmdHeader*)pmm::phys_to_virt(p->mem_phys);
    auto* tbl = (CmdTable*)pmm::phys_to_virt(p->mem_phys + 0x800);
    memset(tbl, 0, sizeof(CmdTable));
    hdr->flags = (uint16_t)(5 | (write ? (1 << 6) : 0));        // 5 dwords FIS
    hdr->prdtl = 1;
    hdr->prdbc = 0;
    tbl->prdt[0].dba  = (uint32_t)p->bounce_phys;
    tbl->prdt[0].dbau = (uint32_t)(p->bounce_phys >> 32);
    tbl->prdt[0].dbc  = bytes - 1;

    uint8_t* f = tbl->cfis;
    f[0] = 0x27;                 // FIS_TYPE_REG_H2D
    f[1] = 0x80;                 // command, not control
    f[2] = command;
    f[4] = (uint8_t)lba; f[5] = (uint8_t)(lba >> 8); f[6] = (uint8_t)(lba >> 16);
    f[7] = 1 << 6;               // LBA mode
    f[8] = (uint8_t)(lba >> 24); f[9] = (uint8_t)(lba >> 32); f[10] = (uint8_t)(lba >> 40);
    f[12] = (uint8_t)count; f[13] = (uint8_t)(count >> 8);

    if (!wait_clear(p->regs, P_TFD, TFD_BSY | TFD_DRQ)) return false;
    wr(p->regs, P_IS, 0xFFFFFFFF);
    wr(p->regs, P_CI, 1);
    for (uint32_t spins = 0; spins < 100000000; spins++) {
        if (!(rd(p->regs, P_CI) & 1)) break;
        if (rd(p->regs, P_IS) & IS_TFES) return false;
        cpu::pause();
    }
    if (rd(p->regs, P_CI) & 1) return false;
    return !(rd(p->regs, P_TFD) & TFD_ERR);
}

bool rw(BlockDevice* dev, uint64_t lba, uint32_t count, void* buf, bool write) {
    auto* p = (Port*)dev->driver;
    MutexGuard g(p->lock);
    if(p->failed||lba>dev->sectors||count>dev->sectors-lba)return false;
    auto* bounce = (uint8_t*)pmm::phys_to_virt(p->bounce_phys);
    while (count) {
        uint32_t n = count > MAX_SECTORS ? MAX_SECTORS : count;
        if (write) memcpy(bounce, buf, n * 512);
        if(!issue(p,write?ATA_WRITE_DMA_EXT:ATA_READ_DMA_EXT,lba,n,n*512,write)){
            // A timed-out command may still access its buffer. Do not reuse
            // it for subsequent I/O; no automatic recovery is implemented.
            p->failed=true;stop(p);
            kprintf("  ahci: I/O failed; port disabled until reboot\n");
            return false;
        }
        if (!write) memcpy(buf, bounce, n * 512);
        lba += n; count -= n; buf = (uint8_t*)buf + n * 512;
    }
    return true;
}

bool ahci_read(BlockDevice* d, uint64_t lba, uint32_t c, void* buf)        { return rw(d, lba, c, buf, false); }
bool ahci_write(BlockDevice* d, uint64_t lba, uint32_t c, const void* buf) { return rw(d, lba, c, (void*)buf, true); }

// Wait on the timer tick: runs during boot, before the scheduler.
bool wait_until(volatile uint8_t* r, uint32_t off, uint32_t mask, uint32_t want, uint64_t ms) {
    uint64_t end = timer::uptime_ms() + ms + 10;
    while ((rd(r, off) & mask) != want) { if (timer::uptime_ms() > end) return false; cpu::pause(); }
    return true;
}

bool link_up(volatile uint8_t* r) { uint32_t s = rd(r, P_SSTS); return (s & 0xF) == 3 && ((s >> 8) & 0xF) == 1; }

void setup_port(int i) {
    auto* p = new Port{};
    p->regs = hba + 0x100 + i * 0x80;
    p->mem_phys = pmm::alloc_page();
    if (!p->mem_phys) { delete p; return; }

    if(!stop(p)){
        // The firmware's previous DMA addresses are still installed; our
        // new page has not been published to the controller.
        pmm::free_page(p->mem_phys);delete p;
        kprintf("  ahci: firmware DMA did not stop; port skipped\n");return;
    }
    wr(p->regs, P_CLB, (uint32_t)p->mem_phys);
    wr(p->regs, P_CLBU, (uint32_t)(p->mem_phys >> 32));
    wr(p->regs, P_FB, (uint32_t)(p->mem_phys + 0x400));
    wr(p->regs, P_FBU, (uint32_t)((p->mem_phys + 0x400) >> 32));
    auto* hdr = (CmdHeader*)pmm::phys_to_virt(p->mem_phys);
    hdr->ctba  = (uint32_t)(p->mem_phys + 0x800);
    hdr->ctbau = (uint32_t)((p->mem_phys + 0x800) >> 32);
    wr(p->regs, P_SERR, 0xFFFFFFFF);
    wr(p->regs, P_IS, 0xFFFFFFFF);
    wr(p->regs, P_IE, 0);

    // Firmware with fast boot may leave ports untouched: spin up, and if the
    // link does not come up, send a COMRESET (AHCI 1.3, 10.4.2).
    wr(p->regs, P_CMD, rd(p->regs, P_CMD) | CMD_FRE | CMD_SUD | CMD_POD);
    if (!wait_until(p->regs, P_SSTS, 0xF, 3, 20)) {
        wr(p->regs, P_SCTL, (rd(p->regs, P_SCTL) & ~0xFu) | 1);
        uint64_t reset_start=timer::uptime_ms();
        while(timer::uptime_ms()-reset_start<2)cpu::pause();    // COMRESET assertion >= 1 ms
        wr(p->regs, P_SCTL, rd(p->regs, P_SCTL) & ~0xFu);
        wait_until(p->regs, P_SSTS, 0xF, 3, 200);
    }
    if (!link_up(p->regs)) { abandon(p); return; }
    wr(p->regs, P_SERR, 0xFFFFFFFF);
    // the device signature arrives with its first D2H FIS, once BSY clears
    if (!wait_until(p->regs, P_TFD, TFD_BSY | TFD_DRQ, 0, 3000) || rd(p->regs, P_SIG) != 0x00000101) {
        abandon(p); return;   // empty, ATAPI drive or not ready
    }
    p->bounce_phys = pmm::alloc_pages(BOUNCE_PAGES);
    if (!p->bounce_phys) { abandon(p); return; }
    start(p);

    // IDENTIFY DEVICE
    if (!issue(p, ATA_IDENTIFY, 0, 0, 512, false)) { kprintf("  ahci: port %d IDENTIFY selhal\n", i); abandon(p);return; }
    auto* id = (uint16_t*)pmm::phys_to_virt(p->bounce_phys);
    uint64_t sectors = *(uint64_t*)(id + 100);
    if (!sectors) sectors = *(uint32_t*)(id + 60);
    for (int w = 0; w < 20; w++) { p->dev.model[w * 2] = (char)(id[27 + w] >> 8); p->dev.model[w * 2 + 1] = (char)id[27 + w]; }
    for (int c = 39; c >= 0 && p->dev.model[c] == ' '; c--) p->dev.model[c] = 0;

    ksnprintf(p->dev.name, sizeof(p->dev.name), "sata%d", disk_count++);
    p->dev.sectors = sectors;
    p->dev.read = ahci_read;
    p->dev.write = ahci_write;
    p->dev.driver = p;
    ports[i] = p;
    block::add(&p->dev);
}

} // namespace

namespace ahci {

int init() {
    for (int nth = 0;; nth++) {
        const pci::Device* d = pci::find_class(0x01, 0x06, 0x01, nth);
        if (!d) break;
        uint32_t raw=pci::read32(*d,0x24);
        uint64_t bar=pci::bar_address(*d,5);
        if(!bar||(raw&1)||(bar&0x3ff)){
            kprintf("  ahci: invalid ABAR; controller skipped\n");continue;
        }
        uint16_t command=pci::read16(*d,4);
        pci::write16(*d,4,command|2);
        hba=(volatile uint8_t*)vmm::map_mmio(bar,0x1100);
        if(rd(hba,HBA_CAP)==0xffffffffu){
            pci::write16(*d,4,command);
            kprintf("  ahci: registers inaccessible\n");continue;
        }

        if (rd(hba, HBA_CAP2) & 1) {                                   // BIOS/OS handoff
            wr(hba, HBA_BOHC, rd(hba, HBA_BOHC) | 2);
            // Wait for both BIOS ownership and BIOS busy to clear. Never
            // program DMA registers while firmware still owns the HBA.
            if(!wait_until(hba,HBA_BOHC,1u|16u,0,2000)){
                pci::write16(*d,4,command);
                kprintf("  ahci: BIOS ownership timeout; controller skipped\n");continue;
            }
        }
        pci::enable_bus_master(*d);
        wr(hba, HBA_GHC, rd(hba, HBA_GHC) | (1u << 31));               // AHCI enable
        uint32_t pi = rd(hba, HBA_PI);
        for (int i = 0; i < 32; i++) {
            if (!(pi & (1u << i))) continue;
            setup_port(i);                                             // spins up, checks for a SATA disk
        }
    }
    return disk_count;
}

}
