// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
//
// NVMe driver (NVM Express 1.4 base): one admin queue pair and one I/O queue
// pair per controller, polled completions. Each namespace becomes a block
// device "nvmeXnY" with 512-byte sectors; 4 KiB-formatted namespaces are
// handled with read-modify-write for unaligned requests.
#include "nvme.h"
#include "../../common/nvme_limits.h"
#include "block.h"
#include "pci.h"
#include "serial.h"
#include "../lib/mutex.h"
#include "../lib/print.h"
#include "../lib/string.h"
#include "../mm/pmm.h"
#include "../mm/vmm.h"
#include "../sched/timer.h"

namespace {

struct Sqe { uint32_t cdw0, nsid, cdw2, cdw3; uint64_t mptr, prp1, prp2; uint32_t cdw10, cdw11, cdw12, cdw13, cdw14, cdw15; };
struct Cqe { uint32_t result, reserved; uint16_t sq_head, sq_id, cid, status; };
static_assert(sizeof(Sqe) == 64 && sizeof(Cqe) == 16);

constexpr uint32_t XFER_PAGES = 16;                       // 64 KiB bounce buffer per controller

struct Queue {
    volatile Sqe* sq; volatile Cqe* cq;
    uint64_t sq_phys, cq_phys;
    uint32_t tail, head, phase, id;
    volatile uint32_t* sq_db; volatile uint32_t* cq_db;
};

struct Controller {
    volatile uint8_t* regs;
    uint32_t stride, depth;
    bool failed;
    Queue admin, io;
    uint16_t cid;
    uint64_t buf_phys, prp_phys;                          // bounce buffer + PRP list page
    uint32_t max_bytes;                                   // per command (MDTS and bounce size)
    bool vwc;                                             // volatile write cache: flush after writes
    Mutex lock;
    int index;
    char model[41];
};

struct Namespace {
    BlockDevice dev;
    Controller* hc;
    uint32_t nsid, block;                                 // block size in bytes (512 or 4096)
};

int controllers;

uint32_t r32(volatile uint8_t* b, uint32_t o) { return *(volatile uint32_t*)(b + o); }
uint64_t r64(volatile uint8_t* b, uint32_t o) { return r32(b, o) | (uint64_t)r32(b, o + 4) << 32; }
void w32(volatile uint8_t* b, uint32_t o, uint32_t v) { *(volatile uint32_t*)(b + o) = v; }
void w64(volatile uint8_t* b, uint32_t o, uint64_t v) { w32(b, o, (uint32_t)v); w32(b, o + 4, (uint32_t)(v >> 32)); }

void log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void log(const char* fmt, ...) {
    char line[200];
    __builtin_va_list ap; __builtin_va_start(ap, fmt);
    kvsnprintf(line, sizeof(line), fmt, ap);
    __builtin_va_end(ap);
    serial::write("[nvme] "); serial::write(line); serial::write("\r\n");
}

bool wait_ready(Controller& c, bool ready, uint64_t ms) {
    uint64_t end = timer::uptime_ms() + ms;
    while (((r32(c.regs, 0x1C) & 1) != 0) != ready) {
        if (r32(c.regs, 0x1C) & 2) return false;          // CSTS.CFS: fatal
        if (timer::uptime_ms() > end) return false;
        asm volatile("pause");
    }
    return true;
}

bool init_queue(Controller& c, Queue& q, uint32_t id) {
    q.sq_phys = pmm::alloc_page(); q.cq_phys = pmm::alloc_page();
    if (!q.sq_phys || !q.cq_phys) return false;
    q.sq = (volatile Sqe*)pmm::phys_to_virt(q.sq_phys);
    q.cq = (volatile Cqe*)pmm::phys_to_virt(q.cq_phys);
    q.tail = q.head = 0; q.phase = 1;q.id=id;
    q.sq_db = (volatile uint32_t*)(c.regs + 0x1000 + (2 * id) * c.stride);
    q.cq_db = (volatile uint32_t*)(c.regs + 0x1000 + (2 * id + 1) * c.stride);
    return true;
}

// No automatic recovery: a timed-out command can still own the shared DMA
// buffers. Permanently fence new work on this controller; retain allocated
// memory until reboot. No reset or memory recycling in this failure path.
uint16_t fence(Controller& c,const char* why){
    c.failed=true;
    log("controller %d fenced: %s; DMA memory retained until reboot",c.index,why);
    return 0xffff;
}
// submit and wait; returns status (0 success), 0xffff on unsafe completion
uint16_t submit(Controller& c, Queue& q, Sqe cmd, uint32_t* result = nullptr, uint64_t timeout_ms = 5000) {
    if(c.failed)return 0xffff;
    uint32_t state=r32(c.regs,0x1c);
    if((state&3)!=1)return fence(c,"controller not ready");
    cmd.cdw0 = (cmd.cdw0 & 0xFFFF) | (uint32_t)(++c.cid) << 16;
    volatile Sqe& slot = q.sq[q.tail];
    memcpy((void*)&slot, &cmd, sizeof(cmd));
    q.tail = nvme_limits::next(q.tail,c.depth);
    asm volatile("" ::: "memory");
    *q.sq_db = q.tail;
    uint64_t end = timer::uptime_ms() + timeout_ms;
    for (;;) {
        volatile Cqe& e = q.cq[q.head];
        if ((e.status & 1) == q.phase) {
            asm volatile("" ::: "memory");
            uint16_t status = e.status >> 1, cid = e.cid;
            uint32_t res = e.result;
            if(!nvme_limits::completion(cid,e.sq_id,e.sq_head,c.cid,q.id,c.depth))
                return fence(c,"unexpected completion");
            q.head = nvme_limits::next(q.head,c.depth);
            if (!q.head) q.phase ^= 1;
            *q.cq_db = q.head;
            if (result) *result = res;
            return status;
        }
        if((r32(c.regs,0x1c)&3)!=1)return fence(c,"controller failed");
        if(timer::uptime_ms()>end)return fence(c,"completion timeout");
        asm volatile("pause");
    }
}

// PRPs for a transfer of len bytes from the bounce buffer
void set_prps(Controller& c, Sqe& cmd, uint32_t len) {
    cmd.prp1 = c.buf_phys;
    uint32_t pages = (len + 4095) / 4096;
    if (pages <= 1) cmd.prp2 = 0;
    else if (pages == 2) cmd.prp2 = c.buf_phys + 4096;
    else {
        auto* list = (uint64_t*)pmm::phys_to_virt(c.prp_phys);
        for (uint32_t i = 1; i < pages; i++) list[i - 1] = c.buf_phys + i * 4096ULL;
        cmd.prp2 = c.prp_phys;
    }
}

bool io(Namespace& ns, bool write, uint64_t dlba, uint32_t blocks) {     // on the bounce buffer
    Controller& c = *ns.hc;
    Sqe cmd{};
    cmd.cdw0 = write ? 0x01 : 0x02;
    cmd.nsid = ns.nsid;
    set_prps(c, cmd, blocks * ns.block);
    cmd.cdw10 = (uint32_t)dlba; cmd.cdw11 = (uint32_t)(dlba >> 32);
    cmd.cdw12 = blocks - 1;
    uint16_t st = submit(c, c.io, cmd);
    if (st) { log("%s %s LBA %lu: stav 0x%x", ns.dev.name, write ? "zapis" : "cteni", dlba, st); return false; }
    if (write && c.vwc) {
        Sqe flush{}; flush.cdw0 = 0x00; flush.nsid = ns.nsid;
        if (submit(c, c.io, flush)) return false;
    }
    return true;
}

bool rw(BlockDevice* dev, uint64_t lba, uint32_t count, void* buf, bool write) {
    auto& ns = *(Namespace*)dev->driver;
    Controller& c = *ns.hc;
    MutexGuard g(c.lock);
    if(c.failed||lba>dev->sectors||count>dev->sectors-lba||(count&&!buf))return false;
    auto* bounce = (uint8_t*)pmm::phys_to_virt(c.buf_phys);
    uint32_t per = ns.block / 512;                         // 512-byte sectors per device block
    auto* p = (uint8_t*)buf;
    while (count) {
        uint64_t dlba = lba / per;
        auto part=nvme_limits::chunk(lba,count,ns.block,c.max_bytes);
        if(!part.sectors)return false;
        uint32_t skip=part.skip,blocks=part.blocks,n=part.sectors;
        bool partial = skip || (skip + n) % per;
        if (write) {
            if (partial && !io(ns, false, dlba, blocks)) return false;   // read-modify-write
            memcpy(bounce + skip * 512, p, n * 512);
            if (!io(ns, true, dlba, blocks)) return false;
        } else {
            if (!io(ns, false, dlba, blocks)) return false;
            memcpy(p, bounce + skip * 512, n * 512);
        }
        lba += n; count -= n; p += n * 512;
    }
    return true;
}

bool nvme_read(BlockDevice* d, uint64_t lba, uint32_t c, void* buf)        { return rw(d, lba, c, buf, false); }
bool nvme_write(BlockDevice* d, uint64_t lba, uint32_t c, const void* buf) { return rw(d, lba, c, (void*)buf, true); }

void copy_string(char* out, const uint8_t* in, int len) {
    int n = 0;
    for (int i = 0; i < len; i++) out[n++] = (char)in[i];
    while (n && (out[n - 1] == ' ' || !out[n - 1])) n--;
    out[n] = 0;
}

int bring_up(const pci::Device& dev, int index) {
    uint32_t raw=pci::read32(dev,0x10);
    uint64_t bar=pci::bar_address(dev,0);
    if(!bar||(raw&1)||((raw>>1)&3)==1||((raw>>1)&3)==3||(bar&0xfff)||bar>=(1ULL<<52)){
        log("invalid NVMe BAR");return 0;
    }
    uint16_t command=pci::read16(dev,4);
    pci::write16(dev,4,command|2);  // memory decoding only; preserve firmware DMA state
    auto* c = new Controller{};
    c->index = index;
    c->regs = (volatile uint8_t*)vmm::map_mmio(bar, 0x1000);
    uint64_t cap = r64(c->regs, 0);
    c->depth=nvme_limits::queue_depth(cap);
    if(!c->depth){pci::write16(dev,4,command);delete c;log("unsupported NVMe capabilities");return 0;}
    c->stride = 4u << ((cap >> 32) & 0xF);
    uint64_t timeout = ((cap >> 24) & 0xFF) * 500 + 500;
    c->regs = (volatile uint8_t*)vmm::map_mmio(bar, 0x1000 + 4 * c->stride);

    w32(c->regs, 0x14, r32(c->regs, 0x14) & ~1u);         // CC.EN = 0
    if(!wait_ready(*c,false,timeout)){log("radic se nezastavil");return 0;}
    if(!init_queue(*c,c->admin,0))return 0;
    pci::enable_bus_master(dev);
    log("controller %d queue depth=%u",index,c->depth);
    w32(c->regs, 0x24, (c->depth - 1) << 16 | (c->depth - 1)); // AQA
    w64(c->regs, 0x28, c->admin.sq_phys);
    w64(c->regs, 0x30, c->admin.cq_phys);
    w32(c->regs, 0x0C, 0xFFFFFFFF);                       // INTMS: mask everything, we poll
    w32(c->regs, 0x14, (6u << 16) | (4u << 20) | 1);      // IOSQES 64 B, IOCQES 16 B, 4 KiB pages, enable
    if (!wait_ready(*c, true, timeout)) { log("radic se nespustil (CSTS %x)", r32(c->regs, 0x1C)); return 0; }

    c->buf_phys = pmm::alloc_pages(XFER_PAGES);
    c->prp_phys = pmm::alloc_page();
    if (!c->buf_phys || !c->prp_phys) return 0;

    Sqe id{}; id.cdw0 = 0x06; id.prp1 = c->buf_phys; id.cdw10 = 1;      // identify controller
    if (submit(*c, c->admin, id)) { log("IDENTIFY selhal"); return 0; }
    auto* ident = (const uint8_t*)pmm::phys_to_virt(c->buf_phys);
    copy_string(c->model, ident + 24, 40);
    uint8_t mdts = ident[77];
    uint32_t nn = *(const uint32_t*)(ident + 516);
    c->vwc = ident[525] & 1;
    c->max_bytes=nvme_limits::max_bytes(mdts);

    if (!init_queue(*c, c->io, 1)) return 0;
    Sqe cq{}; cq.cdw0 = 0x05; cq.prp1 = c->io.cq_phys; cq.cdw10 = (c->depth - 1) << 16 | 1; cq.cdw11 = 1;
    Sqe sq{}; sq.cdw0 = 0x01; sq.prp1 = c->io.sq_phys; sq.cdw10 = (c->depth - 1) << 16 | 1; sq.cdw11 = (1u << 16) | 1;
    if (submit(*c, c->admin, cq) || submit(*c, c->admin, sq)) { log("I/O fronty nelze vytvorit"); return 0; }

    int found = 0;
    for (uint32_t nsid = 1; nsid <= nn && nsid <= 8; nsid++) {
        Sqe in{}; in.cdw0 = 0x06; in.nsid = nsid; in.prp1 = c->buf_phys; in.cdw10 = 0;
        if(submit(*c,c->admin,in)){if(c->failed)break;continue;}
        auto* d = (const uint8_t*)pmm::phys_to_virt(c->buf_phys);
        uint64_t blocks = *(const uint64_t*)d;
        if (!blocks) continue;                            // inactive namespace
        uint8_t fmt = d[26] & 0xF;
        uint32_t lbaf = *(const uint32_t*)(d + 128 + 4 * fmt);
        uint32_t block_size;uint64_t sectors;
        if(!nvme_limits::namespace_geometry(blocks,d[25],d[26],d[29],lbaf,block_size,sectors)){
            log("namespace %u: unsupported block geometry",nsid);continue;
        }
        auto* ns = new Namespace{};
        ns->hc = c; ns->nsid = nsid; ns->block = block_size;
        ksnprintf(ns->dev.name, sizeof(ns->dev.name), "nvme%dn%u", index, nsid);
        ksnprintf(ns->dev.model, sizeof(ns->dev.model), "%s", c->model);
        ns->dev.sectors = sectors;
        ns->dev.logical_block = ns->block;
        ns->dev.read = nvme_read;
        ns->dev.write = nvme_write;
        ns->dev.driver = ns;
        log("%s: %s, %lu MiB, blok %u B%s", ns->dev.name, c->model, ns->dev.sectors >> 11, ns->block, c->vwc ? ", cache" : "");
        block::add(&ns->dev);
        found++;
    }
    return found;
}

} // namespace

namespace nvme {

int init() {
    int disks = 0;
    for (int nth = 0; nth < 8; nth++) {
        const pci::Device* d = pci::find_class(0x01, 0x08, 0x02, nth);
        if (!d) break;
        disks += bring_up(*d, controllers++);
    }
    return disks;
}

}
