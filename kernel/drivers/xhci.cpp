// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
//
// xHCI host controller driver (eXtensible Host Controller Interface 1.2).
//
// Polled: one command ring and one event ring per controller, one transfer
// ring per endpoint. The "usbd" thread owns enumeration; block I/O for USB
// drives runs in the caller's thread. Both take the controller lock, and
// whoever holds it drains the event ring.
//
// Device classes:
//   hubs      USB 2 and USB 3 hubs, nested, with transaction translators
//   HID       boot-protocol keyboards (translated to PS/2 set-1 scancodes, so
//             layouts and shortcuts are shared with keyboard.cpp) and mice
//   storage   bulk-only transport + SCSI, as block devices usbN; FAT32
//             partitions are mounted under /media
#include "../sys/fs_policy.h"
#include "xhci.h"
#include "../../common/xhci_limits.h"
#include "block.h"
#include "keyboard.h"
#include "mouse.h"
#include "pci.h"
#include "serial.h"
#include "../fs/exfat.h"
#include "../fs/fat32.h"
#include "../fs/vfs.h"
#include "../lib/bkl.h"
#include "../lib/mutex.h"
#include "../lib/print.h"
#include "../lib/string.h"
#include "../mm/pmm.h"
#include "../mm/vmm.h"
#include "../sched/sched.h"
#include "../sched/timer.h"

namespace {

// ------------------------------------------------------------------ TRBs
struct Trb { uint64_t param; uint32_t status; uint32_t control; };
static_assert(sizeof(Trb) == 16);

enum : uint32_t {
    T_NORMAL = 1, T_SETUP = 2, T_DATA = 3, T_STATUS = 4, T_LINK = 6,
    T_ENABLE_SLOT = 9, T_DISABLE_SLOT = 10, T_ADDRESS = 11, T_CONFIGURE = 12, T_EVALUATE = 13,
    T_RESET_EP = 14, T_SET_DEQUEUE = 16,
    T_TRANSFER_EVENT = 32, T_COMMAND_DONE = 33, T_PORT_CHANGE = 34,
};
enum : uint32_t { CC_SUCCESS = 1, CC_STALL = 6, CC_SHORT = 13 };
enum : uint32_t { TRB_ISP = 1 << 2, TRB_CH = 1 << 4, TRB_IOC = 1 << 5 };

inline void barrier() { asm volatile("" ::: "memory"); }

// Never publish a DMA address outside the controller's address width.
uint64_t dma_alloc(uint64_t pages,bool ac64){
    uint64_t p=pmm::alloc_pages(pages);
    if(p&&!xhci_limits::dma_range(p,pages,ac64)){pmm::free_pages(p,pages);return 0;}
    return p;
}

constexpr int RING = 256;            // TRBs per page; the last one is the link

struct Ring {
    volatile Trb* trb = nullptr;
    uint64_t phys = 0;
    uint32_t enq = 0, cycle = 1;

    bool init(bool ac64) {
        phys = dma_alloc(1,ac64);
        if (!phys) return false;
        trb = (volatile Trb*)pmm::phys_to_virt(phys);
        enq = 0; cycle = 1;
        trb[RING - 1].param = phys;
        trb[RING - 1].status = 0;
        trb[RING - 1].control = (T_LINK << 10) | (1 << 1);      // toggle cycle
        return true;
    }
    void release() { if (phys) pmm::free_page(phys); phys = 0; trb = nullptr; }
    uint64_t current() const { return phys + enq * 16; }
    uint64_t push(uint64_t param, uint32_t status, uint32_t control) {
        volatile Trb& t = trb[enq];
        uint64_t addr = current();
        t.param = param;
        t.status = status;
        barrier();
        t.control = (control & ~1u) | cycle;                    // cycle bit last: hands the TRB over
        if (++enq == RING - 1) {
            volatile Trb& link = trb[RING - 1];
            link.control = (link.control & ~(1u | TRB_CH)) | cycle | (control & TRB_CH);   // keep a TD chained across the link
            cycle ^= 1;
            enq = 0;
        }
        return addr;
    }
};

// ------------------------------------------------------------------ state
constexpr int MAX_HC = 4, MAX_DEV = 32, MAX_DISKS = 8;

struct Controller {
    pci::Device pci;
    volatile uint8_t* cap;
    volatile uint8_t* op;
    volatile uint8_t* rt;
    volatile uint32_t* db;
    bool ac64, fenced;
    uint64_t mmio_size;
    uint32_t slots, ports, ctx;           // ctx: context size, 32 or 64 bytes
    volatile uint64_t* dcbaa;
    Ring cmd;
    volatile Trb* ev; uint64_t ev_phys; uint32_t ev_idx, ev_cycle;
    volatile bool cmd_done; uint32_t cmd_code, cmd_slot; uint64_t cmd_trb;
    uint8_t major[256];                   // USB major revision per port (2 or 3), from protocol caps
    bool changed[256];
    Mutex lock;
    int index;
};

enum Kind { K_NONE, K_KEYBOARD, K_MOUSE, K_HUB, K_STORAGE, K_OTHER };

struct Device;
struct Disk {
    BlockDevice dev;
    Device* usb;                          // null once unplugged
    uint32_t block;                       // logical block size
    uint64_t blocks;
    bool registered, removed;
    char mounted[8][32];                  // /media paths mounted from this disk
};

struct Device {
    bool used, io_failed;
    Controller* hc;
    uint8_t slot, speed;
    // topology
    Device* parent;                       // hub, or null on a root port
    uint8_t port;                         // port on the parent hub, or root port
    uint8_t root_port, depth;
    uint32_t route;
    uint8_t tt_slot, tt_port;             // transaction translator for LS/FS behind a HS hub
    // control
    Ring ep0;
    uint64_t in_phys, out_phys, buf_phys;
    uint8_t* buf;                         // control data 0..2047, HID reports at 2048, CBW/CSW at 3072
    uint16_t vendor, product;
    uint8_t cls, sub, proto, iface, config;
    Kind kind;
    volatile bool xfer_done; uint32_t xfer_code, xfer_left;
    bool xfer_pending;
    uint64_t xfer_setup_trb,xfer_data_trb,xfer_status_trb;
    // HID
    uint8_t dci; Ring intr;
    uint16_t report_len;
    uint8_t last[8];
    uint8_t repeat_key; uint64_t repeat_at;
    bool active;
    uint32_t reports;
    // hub
    uint8_t hub_ports; bool hub_ss;
    uint32_t hub_attached;                // bitmap of ports with a child
    uint64_t hub_poll_at;
    // storage
    uint8_t in_dci, out_dci, in_addr, out_addr;
    uint16_t in_mps, out_mps;
    Ring bin, bout;
    volatile bool bulk_done; uint32_t bulk_code, bulk_left; uint8_t bulk_dci;
    uint64_t data_phys;                   // 64 KiB DMA buffer
    uint32_t tag;
    Disk* disk;
};

Controller hcs[MAX_HC];
int hc_count;
Device devs[MAX_DEV];
Disk disks[MAX_DISKS];
int disk_names;

uint32_t r32(volatile uint8_t* b, uint32_t off) { return *(volatile uint32_t*)(b + off); }
void w32(volatile uint8_t* b, uint32_t off, uint32_t v) { *(volatile uint32_t*)(b + off) = v; }
void w64(volatile uint8_t* b, uint32_t off, uint64_t v) { w32(b, off, (uint32_t)v); w32(b, off + 4, (uint32_t)(v >> 32)); }

void log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void log(const char* fmt, ...) {
    char line[200];
    __builtin_va_list ap; __builtin_va_start(ap, fmt);
    kvsnprintf(line, sizeof(line), fmt, ap);
    __builtin_va_end(ap);
    serial::write("[usb] "); serial::write(line); serial::write("\r\n");
}

// "5" on a root port, "5.3.2" behind hubs
void path_of(uint8_t root, uint32_t route, uint8_t depth, char* out, size_t size) {
    size_t n = (size_t)ksnprintf(out, size, "%u", root);
    for (uint8_t i = 0; i < depth && n < size; i++) n += (size_t)ksnprintf(out + n, size - n, ".%u", (route >> (4 * i)) & 0xF);
}

const char* where(const Device& d) {
    static char text[40], path[24];
    path_of(d.root_port, d.route, d.depth, path, sizeof(path));
    ksnprintf(text, sizeof(text), "port %s", path);
    return text;
}

// ------------------------------------------------------------------ root ports
constexpr uint32_t PORTSC = 0x400;
constexpr uint32_t P_CCS = 1, P_PED = 2, P_PR = 1 << 4, P_PP = 1 << 9, P_PRC = 1 << 21, P_WPR = 1u << 31;
constexpr uint32_t P_CHANGES = 0x7Fu << 17;
constexpr uint32_t P_KEEP = P_PP | (3 << 14) | (7 << 25);    // RW bits that must be written back

uint32_t portsc(Controller& c, uint32_t p) { return r32(c.op, PORTSC + 0x10 * (p - 1)); }
void port_set(Controller& c, uint32_t p, uint32_t bits) {
    w32(c.op, PORTSC + 0x10 * (p - 1), (portsc(c, p) & P_KEEP) | bits);
}

// ------------------------------------------------------------------ events (controller lock held)
Device* device_of(Controller& c, uint32_t slot) {
    for (auto& d : devs) if (d.used && d.hc == &c && d.slot == slot) return &d;
    return nullptr;
}

void handle_report(Device& d, uint32_t code, uint32_t left);

void process_events(Controller& c) {
    for (unsigned budget=0;budget<RING&&!c.fenced;budget++) {
        volatile Trb& t = c.ev[c.ev_idx];
        uint32_t control = t.control;
        if ((control & 1) != c.ev_cycle) break;
        barrier();
        uint64_t param = t.param; uint32_t status = t.status;
        if (++c.ev_idx == RING) { c.ev_idx = 0; c.ev_cycle ^= 1; }
        w64(c.rt, 0x20 + 0x18, (c.ev_phys + c.ev_idx * 16) | 8);   // ERDP, clear EHB
        uint32_t type = (control >> 10) & 0x3F;
        if (type == T_COMMAND_DONE) {
            c.cmd_code = status >> 24; c.cmd_slot = control >> 24; c.cmd_trb = param; c.cmd_done = true;
        } else if (type == T_TRANSFER_EVENT) {
            Device* d = device_of(c, control >> 24);
            uint32_t ep = (control >> 16) & 0x1F;
            if (!d) continue;
            if(ep==1){
                if(!d->xfer_pending||d->io_failed)continue;
                uint32_t code=status>>24,left=status&0xffffff;
                // A short IN data stage can report before the status stage.
                // Keep its residual, but wait for the status TRB before reuse.
                if(d->xfer_data_trb&&param==d->xfer_data_trb&&code==CC_SHORT){
                    d->xfer_left=left;continue;
                }
                if(param==d->xfer_status_trb){
                    d->xfer_code=code;
                    if(left>d->xfer_left)d->xfer_left=left;
                }else if((param==d->xfer_setup_trb||param==d->xfer_data_trb)&&code!=CC_SUCCESS){
                    d->xfer_code=code;d->xfer_left=left;
                }else{
                    d->io_failed=true;d->xfer_code=0;
                }
                d->xfer_done=true;d->xfer_pending=false;
            }
            else if (d->kind == K_STORAGE && (ep == d->in_dci || ep == d->out_dci)) {
                d->bulk_code = status >> 24; d->bulk_left = status & 0xFFFFFF; d->bulk_dci = (uint8_t)ep; d->bulk_done = true;
            } else if (ep == d->dci && d->kind != K_HUB) handle_report(*d, status >> 24, status & 0xFFFFFF);
        } else if (type == T_PORT_CHANGE) {
            uint32_t port = (uint32_t)(param >> 24) & 0xFF;
            if (port && port <= c.ports) c.changed[port] = true;
        }
    }
}

bool wait_flag(Controller& c, volatile bool& flag, uint64_t ms) {
    uint64_t end = timer::uptime_ms() + ms;
    for (;;) {
        process_events(c);
        if(c.fenced)return false;
        if (flag) return true;
        if (timer::uptime_ms() > end) return false;
        sched::sleep_ms(1);
    }
}

uint32_t command(Controller& c, uint64_t param, uint32_t control, uint32_t* slot = nullptr) {
    if(c.fenced)return 0;
    c.cmd_done = false;
    uint64_t trb = c.cmd.push(param, 0, control);
    c.db[0] = 0;
    uint64_t end = timer::uptime_ms() + 2000;
    while (!(c.cmd_done && c.cmd_trb == trb)) {
        process_events(c);
        if (c.cmd_done && c.cmd_trb == trb) break;
        if(c.fenced)return 0;
        if(c.cmd_done||timer::uptime_ms()>end){
            c.fenced=true;
            log("controller fenced: command completion mismatch/timeout; DMA retained");
            return 0;
        }
        sched::sleep_ms(1);
    }
    if (slot) *slot = c.cmd_slot;
    return c.cmd_code;
}

// ------------------------------------------------------------------ contexts
uint32_t* in_ctx(Device& d, int index) {           // 0 = input control, 1 = slot, 2.. = DCI 1..
    return (uint32_t*)((uint8_t*)pmm::phys_to_virt(d.in_phys) + index * d.hc->ctx);
}
uint32_t* out_ctx(Device& d, int dci) { return (uint32_t*)((uint8_t*)pmm::phys_to_virt(d.out_phys) + dci * d.hc->ctx); }
void clear_input(Device& d) { memset(pmm::phys_to_virt(d.in_phys), 0, 4096); }

uint32_t interval_for(const Device& d, uint8_t interval) {
    uint32_t ival;
    if (d.speed >= 3) ival = interval ? interval - 1u : 0;     // HS/SS: 2^(bInterval-1) microframes
    else { ival = 3; while ((1u << (ival + 1)) <= (uint32_t)interval * 8 && ival < 10) ival++; }   // FS/LS: ms
    return ival > 15 ? 15 : ival;
}

// Endpoint context for an input context being built (A0 must already be set)
void add_endpoint(Device& d, uint8_t dci, uint32_t type, uint16_t mps, uint32_t interval, Ring& ring) {
    in_ctx(d, 0)[1] |= 1u << dci;
    uint32_t* e = in_ctx(d, dci + 1);
    e[0] = interval << 16;
    e[1] = (3 << 1) | (type << 3) | ((uint32_t)mps << 16);
    e[2] = (uint32_t)ring.phys | 1; e[3] = (uint32_t)(ring.phys >> 32);
    e[4] = type == 2 || type == 6 ? 3072 : (mps | ((uint32_t)mps << 16));   // bulk: average TRB length; interrupt: max ESIT
    uint32_t* slot = in_ctx(d, 1);
    if (dci > ((slot[0] >> 27) & 0x1F)) slot[0] = (slot[0] & ~(0x1Fu << 27)) | ((uint32_t)dci << 27);
}

// start a Configure Endpoint input context from the current slot context
void begin_configure(Device& d) {
    clear_input(d);
    in_ctx(d, 0)[1] = 1;
    memcpy(in_ctx(d, 1), out_ctx(d, 0), 32);
    in_ctx(d, 1)[3] = 0;                                       // slot state etc. are output-only
}

// ------------------------------------------------------------------ control transfers
enum : uint8_t { D_IN = 0x80, D_CLASS = 0x20, D_IFACE = 0x01, D_OTHER = 0x03, D_ENDPOINT = 0x02 };

bool reset_ep(Device& d, uint32_t dci, Ring& ring) {
    Controller& c = *d.hc;
    if (command(c, 0, (T_RESET_EP << 10) | (d.slot << 24) | (dci << 16)) != CC_SUCCESS) return false;
    return command(c, ring.current() | ring.cycle, (T_SET_DEQUEUE << 10) | (d.slot << 24) | (dci << 16)) == CC_SUCCESS;
}

int control(Device& d, uint8_t type, uint8_t req, uint16_t value, uint16_t index, uint16_t len,uint16_t min_reply=0xffff) {
    Controller& c = *d.hc;
    if(c.fenced||d.io_failed||len>2048)return -1;
    bool in = type & D_IN;
    if(min_reply==0xffff)min_reply=len;
    if(min_reply>len)return -1;
    if(in&&len)memset(d.buf,0,len);
    uint64_t setup = type | (uint64_t)req << 8 | (uint64_t)value << 16 | (uint64_t)index << 32 | (uint64_t)len << 48;
    uint32_t trt = len ? (in ? 3 : 2) : 0;
    d.xfer_done=false;d.xfer_left=0;d.xfer_pending=true;
    d.xfer_setup_trb=d.ep0.push(setup,8,(T_SETUP<<10)|(1<<6)|(trt<<16));
    d.xfer_data_trb=len?d.ep0.push(d.buf_phys,len,(T_DATA<<10)|(in?((1u<<16)|TRB_ISP):0)):0;
    d.xfer_status_trb=d.ep0.push(0,0,(T_STATUS<<10)|TRB_IOC|((len&&in)?0:1u<<16));
    c.db[d.slot] = 1;
    if(!wait_flag(c,d.xfer_done,1000)){d.xfer_pending=false;d.io_failed=true;return -1;}
    if(d.io_failed)return -1;
    if(d.xfer_code==CC_SUCCESS||d.xfer_code==CC_SHORT){
        // Reject undersized replies without reading stale bytes. Hubs have
        // variable-length descriptors, so their caller supplies a minimum.
        if(d.xfer_left<=len&&len-d.xfer_left>=min_reply)return 0;
        return -1;
    }
    if(d.xfer_code==CC_STALL){if(!reset_ep(d,1,d.ep0))d.io_failed=true;}
    else d.io_failed=true;      // xHCI halts EP0 on a stall
    return -(int)d.xfer_code;
}

// ------------------------------------------------------------------ HID
// HID usage -> PS/2 set-1 scancode; 0x100 = E0 prefix
const uint16_t USAGE[0x66] = {
    0, 0, 0, 0,
    0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32, 0x31, 0x18, 0x19,   // a-p
    0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C,                                       // q-z
    0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B,                                       // 1-0
    0x1C, 0x01, 0x0E, 0x0F, 0x39, 0x0C, 0x0D, 0x1A, 0x1B, 0x2B, 0x2B, 0x27, 0x28, 0x29, 0x33, 0x34, 0x35, 0x3A,
    0x3B, 0x3C, 0x3D, 0x3E, 0x3F, 0x40, 0x41, 0x42, 0x43, 0x44, 0x57, 0x58,                           // F1-F12
    0x137, 0x46, 0, 0x152, 0x147, 0x149, 0x153, 0x14F, 0x151, 0x14D, 0x14B, 0x150, 0x148,             // PrtSc..Up
    0x45, 0x135, 0x37, 0x4A, 0x4E, 0x11C, 0x4F, 0x50, 0x51, 0x4B, 0x4C, 0x4D, 0x47, 0x48, 0x49, 0x52, 0x53,
    0x56, 0x15D,                                                                                      // ISO \, Menu
};
const uint16_t MODIFIER[8] = { 0x1D, 0x2A, 0x38, 0x15B, 0x11D, 0x36, 0x138, 0x15C };

void key(uint16_t code, bool down) {
    if (!code) return;
    if (code & 0x100) keyboard::inject_scancode(0xE0);
    keyboard::inject_scancode((uint8_t)(code & 0xFF) | (down ? 0 : 0x80));
}

bool contains(const uint8_t* keys, uint8_t k) { for (int i = 2; i < 8; i++) if (keys[i] == k) return true; return false; }

void keyboard_report(Device& d, const uint8_t* r) {
    if (r[2] == 1) return;                                     // phantom state (rollover)
    uint8_t changed = r[0] ^ d.last[0];
    for (int b = 0; b < 8; b++) if (changed & (1 << b)) key(MODIFIER[b], r[0] & (1 << b));
    for (int i = 2; i < 8; i++)
        if (d.last[i] && !contains(r, d.last[i])) {
            if (d.last[i] < 0x66) key(USAGE[d.last[i]], false);
            if (d.repeat_key == d.last[i]) d.repeat_key = 0;
        }
    for (int i = 2; i < 8; i++)
        if (r[i] > 3 && !contains(d.last, r[i]) && r[i] < 0x66) {
            key(USAGE[r[i]], true);
            d.repeat_key = r[i];                               // USB keyboards do not repeat by themselves
            d.repeat_at = timer::uptime_ms() + 500;
        }
    memcpy(d.last, r, 8);
}

void release_all(Device& d) {
    if (d.kind != K_KEYBOARD) return;
    uint8_t none[8] = {};
    keyboard_report(d, none);
    d.repeat_key = 0;
}

void queue_report(Device& d) {
    d.intr.push(d.buf_phys + 2048, d.report_len, (T_NORMAL << 10) | TRB_IOC | TRB_ISP);
    d.hc->db[d.slot] = d.dci;
}

void handle_report(Device& d, uint32_t code, uint32_t left) {
    if (!d.active||d.io_failed||d.hc->fenced) return;
    if (code != CC_SUCCESS && code != CC_SHORT) {
        log("%s: prenos skoncil kodem %u", where(d), code);
        d.active = false;                                      // re-armed on reconnect
        release_all(d);
        return;
    }
    const uint8_t* r = d.buf + 2048;
    d.reports++;
    uint32_t got = d.report_len > left ? d.report_len - left : 0;
    if (d.kind == K_KEYBOARD && got >= 8) keyboard_report(d, r);
    else if (d.kind == K_MOUSE && got >= 3) mouse::push({(int8_t)r[1], (int8_t)r[2], (uint8_t)(r[0] & 7)});
    queue_report(d);
}

// ------------------------------------------------------------------ storage (bulk-only + SCSI)
constexpr uint32_t DATA_BYTES = 64 * 1024;

// One bulk transfer on the data buffer (or the CBW/CSW area). Lock held.
int bulk(Device& d, bool in, uint64_t phys, uint32_t len, uint32_t* got = nullptr) {
    Controller& c = *d.hc;
    if(c.fenced||d.io_failed)return -1;
    Ring& ring = in ? d.bin : d.bout;
    uint8_t dci = in ? d.in_dci : d.out_dci;
    d.bulk_done = false;
    // one TRB per 4 KiB page: a TRB must not cross a 64 KiB boundary
    uint32_t done = 0;
    do {
        uint32_t n = 4096 - (uint32_t)((phys + done) & 4095);
        if (n > len - done) n = len - done;
        bool last = done + n >= len;
        ring.push(phys + done, n, (T_NORMAL << 10) | TRB_ISP | (last ? TRB_IOC : TRB_CH));
        done += n;
    } while (done < len);
    c.db[d.slot] = dci;
    if(!wait_flag(c,d.bulk_done,10000)||d.bulk_dci!=dci){
        d.io_failed=true;log("%s: bulk timeout/mismatch; device fenced",where(d));return -1;
    }
    if (got) *got = len > d.bulk_left ? len - d.bulk_left : 0;
    if (d.bulk_code == CC_SUCCESS || d.bulk_code == CC_SHORT) return 0;
    if (d.bulk_code == CC_STALL) {                             // clear the halt on both sides
        if(!reset_ep(d,dci,ring)||control(d,D_ENDPOINT,1,0,in?d.in_addr:d.out_addr,0)){
            d.io_failed=true;return -1;
        }
        return -2;
    }
    d.io_failed=true;
    return -1;
}

// SCSI command through BOT; data in/out of d.data_phys. Returns 0, 1 (check condition) or < 0.
int scsi(Device& d, const uint8_t* cdb, uint8_t cdb_len, bool in, uint32_t len) {
    if(d.io_failed||d.hc->fenced)return -1;
    uint8_t* cbw = d.buf + 3072;
    memset(cbw, 0, 31);
    *(uint32_t*)cbw = 0x43425355;
    *(uint32_t*)(cbw + 4) = ++d.tag;
    *(uint32_t*)(cbw + 8) = len;
    cbw[12] = in ? 0x80 : 0;
    cbw[14] = cdb_len;
    memcpy(cbw + 15, cdb, cdb_len);
    if (bulk(d, false, d.buf_phys + 3072, 31) < 0) return -1;
    if (len) {
        int r = bulk(d, in, d.data_phys, len);
        if (r == -1) return -1;                                // a stall here still has a CSW to read
    }
    uint8_t* csw = d.buf + 3200;
    uint32_t got = 0;
    int r = bulk(d, true, d.buf_phys + 3200, 13, &got);
    if (r == -2) r = bulk(d, true, d.buf_phys + 3200, 13, &got);   // spec: retry the CSW once after a stall
    if (r < 0 || got != 13 || *(uint32_t*)csw != 0x53425355 || *(uint32_t*)(csw + 4) != d.tag) {
        control(d, D_CLASS | D_IFACE, 0xFF, 0, d.iface, 0);       // bulk-only mass storage reset
        reset_ep(d, d.in_dci, d.bin); reset_ep(d, d.out_dci, d.bout);
        control(d, D_ENDPOINT, 1, 0, d.in_addr, 0);
        control(d, D_ENDPOINT, 1, 0, d.out_addr, 0);
        return -1;
    }
    return csw[12] == 0 ? 0 : 1;
}

bool disk_io(Disk& k, bool write, uint64_t lba, uint32_t blocks) {     // on the DMA buffer, lock held
    Device& d = *k.usb;
    uint8_t cdb[16] = {};
    uint8_t len;
    if (k.blocks <= 0xFFFFFFFFULL) {
        cdb[0] = write ? 0x2A : 0x28;
        cdb[2] = (uint8_t)(lba >> 24); cdb[3] = (uint8_t)(lba >> 16); cdb[4] = (uint8_t)(lba >> 8); cdb[5] = (uint8_t)lba;
        cdb[7] = (uint8_t)(blocks >> 8); cdb[8] = (uint8_t)blocks;
        len = 10;
    } else {
        cdb[0] = write ? 0x8A : 0x88;
        for (int i = 0; i < 8; i++) cdb[2 + i] = (uint8_t)(lba >> (56 - 8 * i));
        cdb[10] = (uint8_t)(blocks >> 24); cdb[11] = (uint8_t)(blocks >> 16); cdb[12] = (uint8_t)(blocks >> 8); cdb[13] = (uint8_t)blocks;
        len = 16;
    }
    for (int attempt = 0; attempt < 3; attempt++)
        if (scsi(d, cdb, len, !write, blocks * k.block) == 0) return true;
    log("%s: %s LBA %lu selhalo", k.dev.name, write ? "zapis" : "cteni", lba);
    return false;
}

bool disk_rw_locked(BlockDevice* dev, uint64_t lba, uint32_t count, void* buf, bool write);

bool disk_rw(BlockDevice* dev, uint64_t lba, uint32_t count, void* buf, bool write) {
    // Draining the event ring may deliver keyboard reports, which share state
    // with the PS/2 keyboard under the big kernel lock: USB disk I/O takes it.
    bool took = !bkl::held();
    if (took) bkl::enter();
    bool ok = disk_rw_locked(dev, lba, count, buf, write);
    if (took) bkl::leave();
    return ok;
}

bool disk_rw_locked(BlockDevice* dev, uint64_t lba, uint32_t count, void* buf, bool write) {
    Disk& k = *(Disk*)dev->driver;
    if (k.removed || !k.usb) return false;
    Controller& c = *k.usb->hc;
    MutexGuard g(c.lock);
    if (k.removed || !k.usb) return false;
    Device& d = *k.usb;
    if(c.fenced||d.io_failed||lba>dev->sectors||count>dev->sectors-lba||(count&&!buf))return false;
    auto* data = (uint8_t*)pmm::phys_to_virt(d.data_phys);
    uint32_t per = k.block / 512;
    auto* p = (uint8_t*)buf;
    while (count) {
        uint64_t dlba = lba / per;
        uint32_t skip = (uint32_t)(lba % per);
        uint64_t blocks = (uint64_t(skip) + count + per - 1) / per;
        if (blocks > DATA_BYTES / k.block) blocks = DATA_BYTES / k.block;
        uint32_t n = blocks * per - skip;
        if (n > count) n = count;
        bool partial = skip || (skip + n) % per;
        if (write) {
            if (partial && !disk_io(k, false, dlba, blocks)) return false;
            memcpy(data + skip * 512, p, n * 512);
            if (!disk_io(k, true, dlba, blocks)) return false;
        } else {
            if (!disk_io(k, false, dlba, blocks)) return false;
            memcpy(p, data + skip * 512, n * 512);
        }
        lba += n; count -= n; p += n * 512;
    }
    return true;
}
bool disk_read(BlockDevice* d, uint64_t lba, uint32_t c, void* b)        { return disk_rw(d, lba, c, b, false); }
bool disk_write(BlockDevice* d, uint64_t lba, uint32_t c, const void* b) { return disk_rw(d, lba, c, (void*)b, true); }

bool storage_start(Device& d) {
    auto* data = (uint8_t*)pmm::phys_to_virt(d.data_phys);
    uint8_t inquiry[6] = {0x12, 0, 0, 0, 36, 0};
    if (scsi(d, inquiry, 6, true, 36) != 0) { log("%s: INQUIRY selhalo", where(d)); return false; }
    char model[41]; int n = 0;
    for (int i = 8; i < 36 && n < 40; i++) model[n++] = (char)(data[i] >= 32 && data[i] < 127 ? data[i] : ' ');
    while (n && model[n - 1] == ' ') n--;
    model[n] = 0;
    if ((data[0] & 0x1F) != 0) { log("%s: SCSI typ %u neni disk", where(d), data[0] & 0x1F); return false; }

    uint64_t end = timer::uptime_ms() + 8000;                 // card readers report "not ready" for a while
    for (;;) {
        uint8_t tur[6] = {};
        int r = scsi(d, tur, 6, false, 0);
        if (r == 0) break;
        uint8_t sense[6] = {0x03, 0, 0, 0, 18, 0};
        scsi(d, sense, 6, true, 18);
        if (timer::uptime_ms() > end) { log("%s: medium neni pripraveno (sense %x/%x)", where(d), data[2] & 0xF, data[12]); return false; }
        sched::sleep_ms(100);
    }
    uint8_t cap10[10] = {0x25};
    if (scsi(d, cap10, 10, true, 8) != 0) return false;
    uint64_t last = (uint32_t)(data[0] << 24 | data[1] << 16 | data[2] << 8 | data[3]);
    uint32_t block = (uint32_t)(data[4] << 24 | data[5] << 16 | data[6] << 8 | data[7]);
    if (last == 0xFFFFFFFF) {
        uint8_t cap16[16] = {0x9E, 0x10}; cap16[13] = 32;
        if (scsi(d, cap16, 16, true, 32) != 0) return false;
        last = 0; for (int i = 0; i < 8; i++) last = last << 8 | data[i];
        block = (uint32_t)(data[8] << 24 | data[9] << 16 | data[10] << 8 | data[11]);
    }
    if (block != 512 && block != 1024 && block != 2048 && block != 4096) { log("%s: blok %u B nepodporovan", where(d), block); return false; }

    Disk* k = nullptr;
    for (auto& x : disks) if (!x.usb && (!x.registered || x.removed)) { k = &x; break; }
    if (!k) return false;
    memset((void*)k, 0, sizeof(*k));
    k->usb = &d; k->block = block; k->blocks = last + 1;
    ksnprintf(k->dev.name, sizeof(k->dev.name), "usb%d", disk_names++);
    ksnprintf(k->dev.model, sizeof(k->dev.model), "%s", model);
    k->dev.sectors = k->blocks * (block / 512);
    k->dev.read = disk_read; k->dev.write = disk_write;
    k->dev.driver = k;
    k->dev.logical_block = block;
    d.disk = k;
    log("%s: disk %s \"%s\", %lu MiB, blok %u B", where(d), k->dev.name, model, k->dev.sectors >> 11, block);
    return true;                                               // registered by the worker without the lock
}

// Outside the controller lock: partitions are read through disk_rw.
void register_disks() {
    for (auto& k : disks) {
        if (!k.usb || k.registered) continue;
        k.registered = true;
        block::add(&k.dev);
        fs_policy::Grant grant(fs_policy::MOUNTS);           // mount folders under /media
        vfs::mkdir("/media");
        int mounted = 0;
        for (int i = 0; i < block::count(); i++) {
            BlockDevice* b = block::get(i);
            if (b != &k.dev && b->parent != &k.dev) continue;
            vfs::FileSystem* fs = fat32::probe(b) ? fat32::mount(b) : exfat::probe(b) ? exfat::mount(b) : nullptr;
            if (!fs) continue;
            char path[32]; ksnprintf(path, sizeof(path), "/media/%s", b->name);
            vfs::mkdir(path);
            if (!vfs::mount(path, fs, b->name)) { delete fs; continue; }
            if (mounted < 8) ksnprintf(k.mounted[mounted++], 32, "%s", path);
            log("%s (%s) pripojen do %s", b->name, fs->type(), path);
        }
    }
}

void unregister_disks() {
    for (auto& k : disks) {
        if (!k.registered || k.removed || k.usb) continue;
        k.removed = true;
        for (auto& m : k.mounted)
            if (m[0]) { delete vfs::unmount(m); vfs::unlink(m); log("%s odpojen", m); m[0] = 0; }   // drop the empty mount point
        block::remove(&k.dev);
    }
}

// ------------------------------------------------------------------ enumeration
const char* SPEEDS[] = {"?", "Full 12M", "Low 1.5M", "High 480M", "Super 5G", "Super+ 10G", "Super+ 20G"};
const char* kind_name(Kind k) {
    switch (k) {
    case K_KEYBOARD: return "klavesnice";
    case K_MOUSE: return "mys";
    case K_HUB: return "hub";
    case K_STORAGE: return "disk";
    default: return "nepodporovano";
    }
}

void free_device(Device& d) {
    d.ep0.release(); d.intr.release(); d.bin.release(); d.bout.release();
    if (d.in_phys) pmm::free_page(d.in_phys);
    if (d.out_phys) pmm::free_page(d.out_phys);
    if (d.buf_phys) pmm::free_page(d.buf_phys);
    if (d.data_phys) pmm::free_pages(d.data_phys, DATA_BYTES / 4096);
    memset((void*)&d, 0, sizeof(d));
}

void detach_device(Device& d) {
    Controller& c = *d.hc;
    for (auto& child : devs) if (child.used && child.parent == &d) detach_device(child);
    log("%s: odpojeno (%s)", where(d), kind_name(d.kind));
    d.active = false;
    release_all(d);
    if (d.disk) { d.disk->usb = nullptr; d.disk = nullptr; }  // block device dropped by unregister_disks()
    if(command(c,0,(T_DISABLE_SLOT<<10)|(d.slot<<24))!=CC_SUCCESS){
        c.fenced=true;d.io_failed=true;
        log("controller fenced: Disable Slot failed; device DMA retained");
        return;
    }
    c.dcbaa[d.slot] = 0;
    free_device(d);
}

void detach_at(Controller& c, Device* parent, uint32_t port) {
    for (auto& d : devs)
        if (d.used && d.hc == &c && d.parent == parent && d.port == port) detach_device(d);
}

bool reset_root_port(Controller& c, uint32_t p) {
    uint32_t v = portsc(c, p);
    if (!(v & P_CCS)) return false;
    if (c.major[p] == 3 && (v & P_PED)) return true;           // USB 3 ports enable themselves after link training
    port_set(c, p, (c.major[p] == 3 ? P_WPR : P_PR) | P_CHANGES);
    uint64_t end = timer::uptime_ms() + 500;
    while (!(portsc(c, p) & P_PRC)) {
        if (timer::uptime_ms() > end) return false;
        sched::sleep_ms(1);
    }
    port_set(c, p, P_CHANGES);
    sched::sleep_ms(20);                                       // reset recovery (USB 2.0 7.1.7.5)
    return portsc(c, p) & P_PED;
}

void setup_hub(Device& d, uint8_t int_addr, uint16_t int_mps, uint8_t int_interval);
void setup_hid(Device& d, uint8_t ep_addr, uint16_t ep_mps, uint8_t interval);
void setup_storage(Device& d, uint8_t in, uint16_t in_mps, uint8_t out, uint16_t out_mps);

// A device that was just reset on a root port (parent == null) or a hub port.
void enumerate(Controller& c, Device* parent, uint32_t port, uint32_t speed) {
    if(c.fenced)return;
    uint32_t slot = 0;
    if (command(c, 0, T_ENABLE_SLOT << 10, &slot) != CC_SUCCESS || !slot) { log("zadny volny slot"); return; }
    if(slot>c.slots){c.fenced=true;log("controller fenced: invalid slot ID");return;}
    Device* dp = nullptr;
    for (auto& d : devs) if (!d.used) { dp = &d; break; }
    if (!dp) { command(c, 0, (T_DISABLE_SLOT << 10) | (slot << 24)); return; }
    Device& d = *dp;
    memset((void*)&d, 0, sizeof(d));
    d.used = true; d.hc = &c; d.slot = (uint8_t)slot; d.speed = (uint8_t)speed;
    d.parent = parent; d.port = (uint8_t)port;
    if (parent) {
        d.root_port = parent->root_port;
        d.depth = (uint8_t)(parent->depth + 1);
        d.route = parent->route | ((port > 15 ? 15 : port) << (4 * parent->depth));
        if (speed <= 2) {                                      // LS/FS: find the HS hub that translates
            if (parent->speed == 3) { d.tt_slot = parent->slot; d.tt_port = (uint8_t)port; }
            else { d.tt_slot = parent->tt_slot; d.tt_port = parent->tt_port; }
        }
    } else d.root_port = (uint8_t)port;

    d.in_phys=dma_alloc(1,c.ac64);d.out_phys=dma_alloc(1,c.ac64);d.buf_phys=dma_alloc(1,c.ac64);
    if(!d.in_phys||!d.out_phys||!d.buf_phys||!d.ep0.init(c.ac64)){detach_device(d);return;}
    d.buf = (uint8_t*)pmm::phys_to_virt(d.buf_phys);
    c.dcbaa[slot] = d.out_phys;

    uint32_t mps = speed >= 4 ? 512 : speed == 3 ? 64 : 8;
    clear_input(d);
    in_ctx(d, 0)[1] = 0b11;                                    // add slot + EP0
    uint32_t* sl = in_ctx(d, 1);
    sl[0] = d.route | (speed << 20) | (1u << 27);
    sl[1] = (uint32_t)d.root_port << 16;
    sl[2] = d.tt_slot | ((uint32_t)d.tt_port << 8);
    uint32_t* ep = in_ctx(d, 2);
    ep[1] = (3 << 1) | (4 << 3) | (mps << 16);                 // CErr 3, control
    ep[2] = (uint32_t)d.ep0.phys | 1; ep[3] = (uint32_t)(d.ep0.phys >> 32);
    ep[4] = 8;
    uint32_t cc = command(c, d.in_phys, (T_ADDRESS << 10) | (slot << 24));
    if (cc != CC_SUCCESS) { log("%s: Address Device selhal (%u)", where(d), cc); detach_device(d); return; }

    if (control(d, D_IN, 6, 0x0100, 0, 8)) { log("%s: deskriptor nelze precist", where(d)); detach_device(d); return; }
    uint32_t real=xhci_limits::ep0_packet(speed,d.buf[7]);
    if(!real||d.buf[0]<18||d.buf[1]!=1){detach_device(d);return;}
    if (real && real != mps) {                                 // full-speed devices may use 16/32/64
        clear_input(d);
        in_ctx(d, 0)[1] = 0b10;
        uint32_t* e = in_ctx(d, 2);
        memcpy(e, out_ctx(d, 1), 32);
        e[1] = (e[1] & 0xFFFF) | (real << 16);
        command(c, d.in_phys, (T_EVALUATE << 10) | (slot << 24));
    }
    if (control(d, D_IN, 6, 0x0100, 0, 18)) { detach_device(d); return; }
    d.vendor = (uint16_t)(d.buf[8] | d.buf[9] << 8);
    d.product = (uint16_t)(d.buf[10] | d.buf[11] << 8);
    d.cls = d.buf[4];
    if (control(d, D_IN, 6, 0x0200, 0, 9)) { detach_device(d); return; }
    uint16_t total = (uint16_t)(d.buf[2] | d.buf[3] << 8);
    if(total<9||total>2048){detach_device(d);return;}
    d.config = d.buf[5];
    if (control(d, D_IN, 6, 0x0200, 0, total)) { detach_device(d); return; }

    if(!xhci_limits::descriptors(d.buf,total)){log("%s: invalid configuration descriptors",where(d));detach_device(d);return;}
    // Walk the configuration; the first interface we can drive wins.
    struct Iface { uint8_t num, cls, sub, proto, int_addr, int_ival, in_addr, out_addr; uint16_t int_mps, in_mps, out_mps; };
    Iface best{}; bool have = false;
    Iface cur{}; bool open = false;
    auto consider = [&](const Iface& f) {
        if (have) return;
        bool hub = f.cls == 9 && f.int_addr;
        bool hid = f.cls == 3 && f.sub == 1 && (f.proto == 1 || f.proto == 2) && f.int_addr;
        bool msc = f.cls == 8 && f.sub == 6 && f.proto == 0x50 && f.in_addr && f.out_addr;   // SCSI, bulk-only
        if (hub || hid || msc) { best = f; have = true; }
    };
    for (uint32_t off = 0; off + 2 <= total && d.buf[off] >= 2; off += d.buf[off]) {
        const uint8_t* x = d.buf + off;
        if (x[1] == 4) {                                       // interface
            if (open) consider(cur);
            cur = {}; open = x[3]==0; // only the default alternate setting
            cur.num = x[2]; cur.cls = x[5]; cur.sub = x[6]; cur.proto = x[7];
        } else if (x[1] == 5 && open) {                        // endpoint
            uint8_t addr = x[2], attr = x[3] & 3; uint16_t mx = (uint16_t)((x[4] | x[5] << 8) & 0x7FF);
            if (attr == 3 && (addr & 0x80) && !cur.int_addr) { cur.int_addr = addr; cur.int_mps = mx; cur.int_ival = x[6]; }
            if (attr == 2 && (addr & 0x80) && !cur.in_addr) { cur.in_addr = addr; cur.in_mps = mx; }
            if (attr == 2 && !(addr & 0x80) && !cur.out_addr) { cur.out_addr = addr; cur.out_mps = mx; }
        }
    }
    if (open) consider(cur);
    if (!have) {
        d.kind = K_OTHER;
        log("%s: %04x:%04x trida %02x - nepodporovane zarizeni", where(d), d.vendor, d.product, d.cls);
        return;
    }
    d.iface = best.num; d.cls = best.cls; d.sub = best.sub; d.proto = best.proto;
    if (control(d, 0, 9, d.config, 0, 0)) { log("%s: SET_CONFIGURATION selhal", where(d)); return; }
    if (best.cls == 9) setup_hub(d, best.int_addr, best.int_mps, best.int_ival);
    else if (best.cls == 3) setup_hid(d, best.int_addr, best.int_mps, best.int_ival);
    else setup_storage(d, best.in_addr, best.in_mps, best.out_addr, best.out_mps);
}

void setup_hid(Device& d, uint8_t ep_addr, uint16_t ep_mps, uint8_t interval) {
    Controller& c = *d.hc;
    d.kind = d.proto == 1 ? K_KEYBOARD : K_MOUSE;
    control(d, D_CLASS | D_IFACE, 0x0B, 0, d.iface, 0);       // SET_PROTOCOL boot
    if (d.kind == K_KEYBOARD) control(d, D_CLASS | D_IFACE, 0x0A, 0, d.iface, 0);   // SET_IDLE: reports on change only
    if(d.io_failed||c.fenced)return;
    d.dci = (uint8_t)((ep_addr & 0xF) * 2 + 1);
    if (!d.intr.init(c.ac64)) return;
    begin_configure(d);
    add_endpoint(d, d.dci, 7, ep_mps, interval_for(d, interval), d.intr);
    uint32_t cc = command(c, d.in_phys, (T_CONFIGURE << 10) | (d.slot << 24));
    if (cc != CC_SUCCESS) { log("%s: Configure Endpoint selhal (%u)", where(d), cc); return; }
    d.report_len = d.kind == K_KEYBOARD ? 8 : (ep_mps < 8 ? ep_mps : 8);
    d.active = true;
    queue_report(d);
    log("%s: %s %04x:%04x, %s", where(d), kind_name(d.kind), d.vendor, d.product, SPEEDS[d.speed < 7 ? d.speed : 0]);
}

void setup_hub(Device& d, uint8_t int_addr, uint16_t int_mps, uint8_t int_interval) {
    Controller& c = *d.hc;
    d.kind = K_HUB;
    d.hub_ss = d.speed >= 4;
    if (d.depth >= 5) { log("%s: hub je prilis hluboko ve strome", where(d)); return; }
    if (d.hub_ss) control(d, D_CLASS, 12, d.depth, 0, 0);     // SET_HUB_DEPTH
    if (control(d, D_IN | D_CLASS, 6, d.hub_ss ? 0x2A00 : 0x2900, 0, 12, d.hub_ss?12:7)) { log("%s: deskriptor hubu nelze precist", where(d)); return; }
    if(d.buf[0]<(d.hub_ss?12:7)||d.buf[1]!=(d.hub_ss?0x2a:0x29))return;
    d.hub_ports = d.buf[2] > 15 ? 15 : d.buf[2];
    uint16_t chars = (uint16_t)(d.buf[3] | d.buf[4] << 8);
    uint32_t power_ms = d.buf[5] * 2u;
    // tell the controller this slot is a hub, so it can route and translate for children
    d.dci = (uint8_t)((int_addr & 0xF) * 2 + 1);
    if (!d.intr.init(c.ac64)) return;
    begin_configure(d);
    uint32_t* sl = in_ctx(d, 1);
    sl[0] |= 1u << 26;                                         // Hub
    if (d.speed == 3 && d.proto == 2) sl[0] |= 1u << 25;       // multi-TT
    sl[1] = (sl[1] & 0x00FFFFFF) | ((uint32_t)d.hub_ports << 24);
    if (d.speed == 3) sl[2] = (sl[2] & ~(3u << 16)) | ((uint32_t)((chars >> 5) & 3) << 16);
    add_endpoint(d, d.dci, 7, int_mps, interval_for(d, int_interval), d.intr);
    uint32_t cc = command(c, d.in_phys, (T_CONFIGURE << 10) | (d.slot << 24));
    if (cc != CC_SUCCESS) { log("%s: hub Configure Endpoint selhal (%u)", where(d), cc); return; }
    for (uint32_t p = 1; p <= d.hub_ports; p++) control(d, D_CLASS | D_OTHER, 3, 8, (uint16_t)p, 0);   // PORT_POWER
    sched::sleep_ms(power_ms < 100 ? 100 : power_ms);
    d.hub_poll_at = 0;
    log("%s: %s hub %04x:%04x, %u portu, %s", where(d), d.hub_ss ? "USB 3" : "USB 2", d.vendor, d.product, d.hub_ports,
        SPEEDS[d.speed < 7 ? d.speed : 0]);
}

void setup_storage(Device& d, uint8_t in, uint16_t in_mps, uint8_t out, uint16_t out_mps) {
    Controller& c = *d.hc;
    d.kind = K_STORAGE;
    d.in_addr = in; d.out_addr = out; d.in_mps = in_mps; d.out_mps = out_mps;
    d.in_dci = (uint8_t)((in & 0xF) * 2 + 1);
    d.out_dci = (uint8_t)((out & 0xF) * 2);
    d.data_phys = dma_alloc(DATA_BYTES/4096,c.ac64);
    if (!d.data_phys || !d.bin.init(c.ac64) || !d.bout.init(c.ac64)) { d.kind = K_OTHER; return; }
    begin_configure(d);
    add_endpoint(d, d.in_dci, 6, in_mps, 0, d.bin);           // bulk IN
    add_endpoint(d, d.out_dci, 2, out_mps, 0, d.bout);        // bulk OUT
    uint32_t cc = command(c, d.in_phys, (T_CONFIGURE << 10) | (d.slot << 24));
    if (cc != CC_SUCCESS) { log("%s: Configure Endpoint selhal (%u)", where(d), cc); d.kind = K_OTHER; return; }
    d.active = true;
    if (!storage_start(d)) d.kind = K_OTHER;
}

// ------------------------------------------------------------------ hub ports
enum : uint16_t { HUB_CONNECTION = 1, HUB_ENABLE = 2, HUB_RESET = 1 << 4, HUB_LOW = 1 << 9, HUB_HIGH = 1 << 10 };

bool hub_port_status(Device& h, uint32_t p, uint16_t& status, uint16_t& change) {
    if (control(h, D_IN | D_CLASS | D_OTHER, 0, 0, (uint16_t)p, 4)) return false;
    status = (uint16_t)(h.buf[0] | h.buf[1] << 8);
    change = (uint16_t)(h.buf[2] | h.buf[3] << 8);
    return true;
}

void hub_clear_changes(Device& h, uint32_t p, uint16_t change) {
    for (int bit = 0; bit < 6; bit++)                         // C_CONNECTION .. C_RESET (16 + bit); SS: bit 5 = C_BH_RESET (29)
        if (change & (1 << bit)) control(h, D_CLASS | D_OTHER, 1, (uint16_t)(bit == 5 ? 29 : 16 + bit), (uint16_t)p, 0);
    if (change & (1 << 6)) control(h, D_CLASS | D_OTHER, 1, 25, (uint16_t)p, 0);   // C_PORT_LINK_STATE
    if (change & (1 << 7)) control(h, D_CLASS | D_OTHER, 1, 26, (uint16_t)p, 0);   // C_PORT_CONFIG_ERROR
}

void poll_hub(Device& h) {
    Controller& c = *h.hc;
    for (uint32_t p = 1; p <= h.hub_ports; p++) {
        uint16_t st, ch;
        if (!h.used || !hub_port_status(h, p, st, ch)) return;
        if (ch) hub_clear_changes(h, p, ch);
        bool attached = h.hub_attached & (1u << p);
        bool connected = st & HUB_CONNECTION;
        if (attached && (!connected || (ch & 1))) {            // gone, or replaced
            detach_at(c, &h, p);
            h.hub_attached &= ~(1u << p);
            attached = false;
        }
        if (!connected || attached) continue;
        sched::sleep_ms(100);                                  // debounce (USB 2.0 7.1.7.3)
        control(h, D_CLASS | D_OTHER, 3, 4, (uint16_t)p, 0);   // PORT_RESET
        uint64_t end = timer::uptime_ms() + 500;
        bool reset_done = false;
        while (timer::uptime_ms() < end) {
            sched::sleep_ms(10);
            if (!hub_port_status(h, p, st, ch)) return;
            if (ch & (HUB_RESET | (1 << 5))) { reset_done = true; break; }
        }
        hub_clear_changes(h, p, ch);
        if (!reset_done || !(st & HUB_ENABLE)) { log("%s: port %u hubu se neresetoval", where(h), p); continue; }
        sched::sleep_ms(20);
        uint32_t speed = h.hub_ss ? 4 : (st & HUB_LOW) ? 2 : (st & HUB_HIGH) ? 3 : 1;
        h.hub_attached |= 1u << p;
        enumerate(c, &h, p, speed);
    }
}

void scan_root(Controller& c) {
    for (uint32_t p = 1; p <= c.ports; p++) {
        if(c.fenced)return;
        if (!c.changed[p]) continue;
        c.changed[p] = false;
        uint32_t v = portsc(c, p);
        port_set(c, p, v & P_CHANGES);                          // acknowledge
        bool attached = false;
        for (auto& d : devs) if (d.used && d.hc == &c && !d.parent && d.port == p) attached = true;
        if ((v & P_CCS) && !attached) {
            if (!reset_root_port(c, p)) { log("port %u: reset selhal", p); continue; }
            enumerate(c, nullptr, p, (portsc(c, p) >> 10) & 0xF);
        } else if (!(v & P_CCS) && attached) detach_at(c, nullptr, p);
    }
}

void worker(void*) {
    for (int i = 0; i < hc_count; i++) {
        sched::sleep_ms(50);                                    // power-good settle time after PP
        for (uint32_t p = 1; p <= hcs[i].ports; p++) hcs[i].changed[p] = true;
    }
    for (;;) {
        uint64_t now = timer::uptime_ms();
        for (int i = 0; i < hc_count; i++) {
            Controller& c = hcs[i];
            MutexGuard g(c.lock);
            if(c.fenced){
                // Stop issuing work; outstanding DMA allocations stay owned.
                for(auto& d:devs)if(d.used&&d.hc==&c){
                    if(d.active)release_all(d);
                    d.active=false;d.io_failed=true;
                    if(d.disk){d.disk->usb=nullptr;d.disk=nullptr;}
                }
                continue;
            }
            process_events(c);
            scan_root(c);
            for (auto& d : devs)
                if (!c.fenced && d.used && d.hc == &c && !d.io_failed && d.kind == K_HUB && d.hub_ports && now >= d.hub_poll_at) {
                    d.hub_poll_at = now + 250;
                    poll_hub(d);
                }
            for (auto& d : devs)
                if (!c.fenced && d.used && d.hc == &c && !d.io_failed && d.active && d.repeat_key && now >= d.repeat_at) {
                    key(USAGE[d.repeat_key], true);
                    d.repeat_at = now + 33;
                }
        }
        if (vfs::root_fs()) register_disks();                   // lock free for the block layer; /media needs a root
        unregister_disks();
        sched::sleep_ms(2);
    }
}

// ------------------------------------------------------------------ controller bring-up
// init runs before the scheduler: wait on the timer tick, not on sleep
void spin_ms(uint64_t ms) {
    uint64_t end = timer::uptime_ms() + ms + 1000 / timer::HZ;
    while (timer::uptime_ms() < end) asm volatile("pause");
}

bool read_extended_caps(Controller& c) {
    uint32_t off=(r32(c.cap,0x10)>>16)<<2;
    for(unsigned guard=0;off&&guard<64;guard++){
        if(off<0x20||!xhci_limits::fits(off,4,c.mmio_size))return false;
        uint32_t v=r32(c.cap,off);
        if(v==0xffffffffu)return false;
        uint8_t id=v&255;
        if(id==1){
            if(!xhci_limits::fits(off,8,c.mmio_size))return false;
            w32(c.cap,off,v|(1u<<24));
            uint64_t end=timer::uptime_ms()+1000;
            while((r32(c.cap,off)&(1u<<16))&&timer::uptime_ms()<end)spin_ms(1);
            if(r32(c.cap,off)&(1u<<16)){log("BIOS USB ownership timeout");return false;}
            uint32_t ctl=r32(c.cap,off+4);
            w32(c.cap,off+4,(ctl&~0x0000E011u)|0xE0000000u);
        }else if(id==2){
            if(!xhci_limits::fits(off,16,c.mmio_size))return false;
            uint8_t major=v>>24;
            uint32_t ports=r32(c.cap,off+8),first=ports&255,count=(ports>>8)&255;
            if(!first||!count||first+count-1>c.ports)return false;
            for(uint32_t p=first;p<first+count;p++)c.major[p]=major;
        }
        uint32_t next=(v>>8)&255;
        off=next?off+(next<<2):0;
    }
    return off==0;
}

bool bring_up(Controller& c, const pci::Device& dev) {
    c.pci = dev;
    uint32_t raw=pci::read32(dev,0x10);
    uint64_t bar=pci::bar_address(dev,0);
    if(!bar||(raw&1)||((raw>>1)&3)==1||((raw>>1)&3)==3||(bar&0xfff)||bar>=(1ULL<<52))return false;
    uint16_t old_command=pci::read16(dev,4);
    pci::write16(dev,4,old_command|2); // inspect before enabling DMA
    auto reject=[&](){pci::write16(dev,4,old_command);return false;};
    c.cap = (volatile uint8_t*)vmm::map_mmio(bar, 0x1000);
    uint32_t caplen = c.cap[0];
    uint32_t dboff = r32(c.cap, 0x14) & ~3u, rtsoff = r32(c.cap, 0x18) & ~0x1Fu;
    uint32_t hcs1 = r32(c.cap, 0x04), hcs2 = r32(c.cap, 0x08), hcc1 = r32(c.cap, 0x10);
    uint32_t slots = hcs1 & 0xFF;
    uint64_t size=xhci_limits::register_span(caplen,hcs1,dboff,rtsoff);
    if(!size||hcc1==0xffffffffu){log("invalid xHCI register layout");return reject();}
    c.mmio_size=size;c.ac64=hcc1&1;
    c.cap = (volatile uint8_t*)vmm::map_mmio(bar, size);
    c.op = c.cap + caplen;
    c.rt = c.cap + rtsoff;
    c.db = (volatile uint32_t*)(c.cap + dboff);
    c.ports = (hcs1 >> 24) & 0xFF;
    c.ctx = (hcc1 & 4) ? 64 : 32;
    c.slots = slots > MAX_DEV ? MAX_DEV : slots;

    if(!read_extended_caps(c)){log("invalid xHCI extended capabilities or ownership");return reject();}

    // stop and reset
    w32(c.op, 0, r32(c.op, 0) & ~1u);
    for (int i = 0; i < 100 && !(r32(c.op, 4) & 1); i++) spin_ms(1);
    if(!(r32(c.op,4)&1)){log("xHCI halt timeout");return reject();}
    w32(c.op, 0, 2);
    spin_ms(2);
    uint64_t end = timer::uptime_ms() + 1000;
    while ((r32(c.op, 0) & 2) || (r32(c.op, 4) & (1 << 11))) {
        if (timer::uptime_ms() > end) { log("reset radice selhal"); return reject(); }
        spin_ms(1);
    }
    if(!(r32(c.op,4)&1)||!(r32(c.op,8)&1)){log("xHCI requires halted controller and 4 KiB pages");return reject();}
    w32(c.op, 0x38, c.slots);

    uint32_t scratch=xhci_limits::scratchpads(hcs2);
    if(scratch>512){log("xHCI scratchpad array exceeds supported bound");return reject();}
    uint64_t dcbaa=dma_alloc(1,c.ac64),arr=0,erst=0;
    uint32_t allocated=0;
    uint64_t* pads=nullptr;
    auto cleanup=[&](){
        for(uint32_t i=0;i<allocated;i++)pmm::free_page(pads[i]);
        if(arr)pmm::free_page(arr);
        if(dcbaa)pmm::free_page(dcbaa);
        if(erst)pmm::free_page(erst);
        if(c.ev_phys)pmm::free_page(c.ev_phys);
        c.cmd.release();
        return reject();
    };
    if(!dcbaa)return cleanup();
    c.dcbaa=(volatile uint64_t*)pmm::phys_to_virt(dcbaa);
    if(scratch){
        arr=dma_alloc(1,c.ac64);
        if(!arr)return cleanup();
        pads=(uint64_t*)pmm::phys_to_virt(arr);
        for(;allocated<scratch;allocated++){
            pads[allocated]=dma_alloc(1,c.ac64);
            if(!pads[allocated])return cleanup();
        }
        c.dcbaa[0]=arr;
    }
    if(!c.cmd.init(c.ac64))return cleanup();
    c.ev_phys=dma_alloc(1,c.ac64);erst=dma_alloc(1,c.ac64);
    if(!c.ev_phys||!erst)return cleanup();
    // Only now publish any DMA pointers; all allocations have succeeded.
    pci::enable_bus_master(dev);
    w64(c.op,0x30,dcbaa);
    w64(c.op,0x18,c.cmd.phys|1);

    c.ev = (volatile Trb*)pmm::phys_to_virt(c.ev_phys);
    c.ev_idx = 0; c.ev_cycle = 1;
    auto* seg = (volatile uint64_t*)pmm::phys_to_virt(erst);
    seg[0] = c.ev_phys; seg[1] = RING;
    w32(c.rt, 0x20 + 0x00, 1);                                  // IMAN: clear pending, interrupts off
    w32(c.rt, 0x20 + 0x08, 1);                                  // ERSTSZ
    w64(c.rt, 0x20 + 0x18, c.ev_phys);                          // ERDP
    w64(c.rt, 0x20 + 0x10, erst);                               // ERSTBA last

    w32(c.op, 0, 1);                                            // run, no interrupts
    for (int i = 0; i < 100 && (r32(c.op, 4) & 1); i++) spin_ms(1);
    if(r32(c.op,4)&1){
        log("xHCI run timeout; DMA retained");
        w32(c.op,0,0);pci::write16(dev,4,(old_command|2)&~4u);return false;
    }
    if (hcc1 & 8)                                               // port power control
        for (uint32_t p = 1; p <= c.ports; p++) if (!(portsc(c, p) & P_PP)) port_set(c, p, P_PP);
    for (uint32_t p = 1; p <= c.ports; p++) if (!c.major[p]) c.major[p] = 2;
    log("xHCI %02x:%02x.%u %04x:%04x, %u portu, %u slotu, kontext %u B, scratchpad %u",
        dev.bus, dev.slot, dev.func, dev.vendor, dev.device, c.ports, c.slots, c.ctx, scratch);
    return true;
}

} // namespace

namespace xhci {

int init() {
    for (int i = 0; hc_count < MAX_HC; i++) {
        const pci::Device* d = pci::find_class(0x0C, 0x03, 0x30, i);
        if (!d) break;
        Controller& c = hcs[hc_count];
        memset((void*)&c, 0, sizeof(c));
        c.index = hc_count;
        if (bring_up(c, *d)) hc_count++;
    }
    if (hc_count) sched::spawn_kernel("usbd", worker, nullptr);
    return hc_count;
}

int controllers() { return hc_count; }

void path(const DeviceInfo& i, char* out, size_t size) { path_of(i.port, i.route, i.depth, out, size); }

const char* speed_name(uint8_t s) { return SPEEDS[s < 7 ? s : 0]; }

int devices(DeviceInfo* out, int max) {
    int n = 0;
    for (auto& d : devs) {
        if (!d.used || n >= max) continue;
        DeviceInfo& i = out[n++];
        i = {(uint8_t)d.hc->index, d.root_port, d.speed, d.slot, d.vendor, d.product, d.cls, d.sub, d.proto,
             kind_name(d.kind), d.reports, d.route, d.depth, ""};
        if (d.kind == K_STORAGE && d.disk) ksnprintf(i.detail, sizeof(i.detail), "%s", d.disk->dev.name);
        else if (d.kind == K_HUB) ksnprintf(i.detail, sizeof(i.detail), "%u portu", d.hub_ports);
        else if (d.kind == K_KEYBOARD || d.kind == K_MOUSE) ksnprintf(i.detail, sizeof(i.detail), "%u hlaseni", d.reports);
    }
    return n;
}

}
