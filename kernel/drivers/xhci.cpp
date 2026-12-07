// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
//
// xHCI host controller driver (eXtensible Host Controller Interface 1.2).
// Everything is polled from one kernel thread: the command ring, one event
// ring per controller and one transfer ring per endpoint. Supported devices:
// HID boot-protocol keyboards and mice on root ports (hubs are recognised,
// not yet enumerated). Keys are translated to PS/2 set-1 scancodes so USB and
// PS/2 keyboards share the layout and shortcut logic in keyboard.cpp.
#include "xhci.h"
#include "keyboard.h"
#include "mouse.h"
#include "pci.h"
#include "serial.h"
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

inline void barrier() { asm volatile("" ::: "memory"); }

constexpr int RING = 256;            // TRBs per page; the last one is the link

struct Ring {
    volatile Trb* trb = nullptr;
    uint64_t phys = 0;
    uint32_t enq = 0, cycle = 1;

    bool init() {
        phys = pmm::alloc_page();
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
            link.control = (link.control & ~1u) | cycle;
            cycle ^= 1;
            enq = 0;
        }
        return addr;
    }
};

// ------------------------------------------------------------------ state
constexpr int MAX_HC = 4, MAX_DEV = 16;

struct Controller {
    pci::Device pci;
    volatile uint8_t* cap;
    volatile uint8_t* op;
    volatile uint8_t* rt;
    volatile uint32_t* db;
    uint32_t slots, ports, ctx;           // ctx: context size, 32 or 64 bytes
    volatile uint64_t* dcbaa;
    Ring cmd;
    volatile Trb* ev; uint64_t ev_phys; uint32_t ev_idx, ev_cycle;
    volatile bool cmd_done; uint32_t cmd_code, cmd_slot; uint64_t cmd_trb;
    uint8_t major[256];                   // USB major revision per port (2 or 3), from protocol caps
    bool changed[256];
    int index;
};

enum Kind { K_NONE, K_KEYBOARD, K_MOUSE, K_HUB, K_OTHER };

struct Device {
    bool used;
    Controller* hc;
    uint8_t slot, port, speed;
    Ring ep0, intr;
    uint64_t in_phys, out_phys, buf_phys;
    uint8_t* buf;                         // control transfer data (one page)
    uint16_t vendor, product;
    uint8_t cls, sub, proto, iface, dci;
    Kind kind;
    uint16_t report_len;
    uint8_t last[8];
    uint8_t repeat_key; uint64_t repeat_at;
    bool active;
    uint32_t reports;
    volatile bool xfer_done; uint32_t xfer_code;
};

Controller hcs[MAX_HC];
int hc_count;
Device devs[MAX_DEV];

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

// ------------------------------------------------------------------ ports
constexpr uint32_t PORTSC = 0x400;
constexpr uint32_t P_CCS = 1, P_PED = 2, P_PR = 1 << 4, P_PP = 1 << 9, P_PRC = 1 << 21, P_WPR = 1u << 31;
constexpr uint32_t P_CHANGES = 0x7Fu << 17;
constexpr uint32_t P_KEEP = P_PP | (3 << 14) | (7 << 25);    // RW bits that must be written back

uint32_t portsc(Controller& c, uint32_t p) { return r32(c.op, PORTSC + 0x10 * (p - 1)); }
void port_set(Controller& c, uint32_t p, uint32_t bits) {
    w32(c.op, PORTSC + 0x10 * (p - 1), (portsc(c, p) & P_KEEP) | bits);
}

// ------------------------------------------------------------------ events
Device* device_of(Controller& c, uint32_t slot) {
    for (auto& d : devs) if (d.used && d.hc == &c && d.slot == slot) return &d;
    return nullptr;
}

void handle_report(Device& d, uint32_t code, uint32_t left);

void process_events(Controller& c) {
    for (;;) {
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
            if (ep == 1) { d->xfer_code = status >> 24; d->xfer_done = true; }
            else if (ep == d->dci) handle_report(*d, status >> 24, status & 0xFFFFFF);
        } else if (type == T_PORT_CHANGE) {
            uint32_t port = (uint32_t)(param >> 24) & 0xFF;
            if (port && port <= c.ports) c.changed[port] = true;
        }
    }
}

uint32_t command(Controller& c, uint64_t param, uint32_t control, uint32_t* slot = nullptr) {
    c.cmd_done = false;
    uint64_t trb = c.cmd.push(param, 0, control);
    c.db[0] = 0;
    uint64_t end = timer::uptime_ms() + 2000;
    while (!(c.cmd_done && c.cmd_trb == trb)) {
        process_events(c);
        if (c.cmd_done && c.cmd_trb == trb) break;
        if (timer::uptime_ms() > end) { log("prikaz %u bez odpovedi", (control >> 10) & 0x3F); return 0; }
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

// ------------------------------------------------------------------ control transfers
enum : uint8_t { D_IN = 0x80, D_CLASS = 0x20, D_IFACE = 0x01 };

bool reset_ep(Device& d, uint32_t dci, Ring& ring) {
    Controller& c = *d.hc;
    if (command(c, 0, (T_RESET_EP << 10) | (d.slot << 24) | (dci << 16)) != CC_SUCCESS) return false;
    return command(c, ring.current() | ring.cycle, (T_SET_DEQUEUE << 10) | (d.slot << 24) | (dci << 16)) == CC_SUCCESS;
}

int control(Device& d, uint8_t type, uint8_t req, uint16_t value, uint16_t index, uint16_t len) {
    Controller& c = *d.hc;
    bool in = type & D_IN;
    uint64_t setup = type | (uint64_t)req << 8 | (uint64_t)value << 16 | (uint64_t)index << 32 | (uint64_t)len << 48;
    uint32_t trt = len ? (in ? 3 : 2) : 0;
    d.xfer_done = false;
    d.ep0.push(setup, 8, (T_SETUP << 10) | (1 << 6) | (trt << 16));
    if (len) d.ep0.push(d.buf_phys, len, (T_DATA << 10) | (in ? 1u << 16 : 0));
    d.ep0.push(0, 0, (T_STATUS << 10) | (1 << 5) | ((len && in) ? 0 : 1u << 16));
    c.db[d.slot] = 1;
    uint64_t end = timer::uptime_ms() + 1000;
    while (!d.xfer_done) {
        process_events(c);
        if (d.xfer_done) break;
        if (timer::uptime_ms() > end) return -1;
        sched::sleep_ms(1);
    }
    if (d.xfer_code == CC_SUCCESS || d.xfer_code == CC_SHORT) return 0;
    if (d.xfer_code == CC_STALL) reset_ep(d, 1, d.ep0);      // xHCI halts EP0 on a stall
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
    d.intr.push(d.buf_phys + 2048, d.report_len, (T_NORMAL << 10) | (1 << 5) | (1 << 2));
    d.hc->db[d.slot] = d.dci;
}

void handle_report(Device& d, uint32_t code, uint32_t left) {
    if (!d.active) return;
    if (code != CC_SUCCESS && code != CC_SHORT) {
        log("port %u: prenos skoncil kodem %u", d.port, code);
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

// ------------------------------------------------------------------ enumeration
const char* SPEEDS[] = {"?", "Full 12M", "Low 1.5M", "High 480M", "Super 5G", "Super+ 10G", "Super+ 20G"};

void free_device(Device& d) {
    d.ep0.release(); d.intr.release();
    if (d.in_phys) pmm::free_page(d.in_phys);
    if (d.out_phys) pmm::free_page(d.out_phys);
    if (d.buf_phys) pmm::free_page(d.buf_phys);
    memset(&d, 0, sizeof(d));
}

void detach(Controller& c, uint32_t port) {
    for (auto& d : devs) {
        if (!d.used || d.hc != &c || d.port != port) continue;
        log("port %u: odpojeno (%s)", port, d.kind == K_KEYBOARD ? "klavesnice" : d.kind == K_MOUSE ? "mys" : "zarizeni");
        d.active = false;
        release_all(d);
        command(c, 0, (T_DISABLE_SLOT << 10) | (d.slot << 24));
        c.dcbaa[d.slot] = 0;
        free_device(d);
    }
}

bool reset_port(Controller& c, uint32_t p) {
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

void enumerate(Controller& c, uint32_t port) {
    if (!reset_port(c, port)) { log("port %u: reset selhal", port); return; }
    uint32_t speed = (portsc(c, port) >> 10) & 0xF;
    uint32_t slot = 0;
    if (command(c, 0, T_ENABLE_SLOT << 10, &slot) != CC_SUCCESS || !slot) { log("port %u: zadny volny slot", port); return; }
    Device* dp = nullptr;
    for (auto& d : devs) if (!d.used) { dp = &d; break; }
    if (!dp) { command(c, 0, (T_DISABLE_SLOT << 10) | (slot << 24)); return; }
    Device& d = *dp;
    memset(&d, 0, sizeof(d));
    d.used = true; d.hc = &c; d.slot = (uint8_t)slot; d.port = (uint8_t)port; d.speed = (uint8_t)speed;
    d.in_phys = pmm::alloc_page(); d.out_phys = pmm::alloc_page(); d.buf_phys = pmm::alloc_page();
    if (!d.in_phys || !d.out_phys || !d.buf_phys || !d.ep0.init()) { free_device(d); return; }
    d.buf = (uint8_t*)pmm::phys_to_virt(d.buf_phys);
    c.dcbaa[slot] = d.out_phys;

    uint32_t mps = speed >= 4 ? 512 : speed == 3 ? 64 : 8;
    clear_input(d);
    in_ctx(d, 0)[1] = 0b11;                                    // add slot + EP0
    uint32_t* sl = in_ctx(d, 1);
    sl[0] = (speed << 20) | (1u << 27);
    sl[1] = port << 16;
    uint32_t* ep = in_ctx(d, 2);
    ep[1] = (3 << 1) | (4 << 3) | (mps << 16);                 // CErr 3, control
    ep[2] = (uint32_t)d.ep0.phys | 1; ep[3] = (uint32_t)(d.ep0.phys >> 32);
    ep[4] = 8;
    uint32_t cc = command(c, d.in_phys, (T_ADDRESS << 10) | (slot << 24));
    if (cc != CC_SUCCESS) { log("port %u: Address Device selhal (%u)", port, cc); detach(c, port); return; }

    if (control(d, D_IN, 6, 0x0100, 0, 8)) { log("port %u: deskriptor nelze precist", port); detach(c, port); return; }
    uint32_t real = speed >= 4 ? (1u << d.buf[7]) : d.buf[7];
    if (real && real != mps) {                                 // full-speed devices may use 16/32/64
        clear_input(d);
        in_ctx(d, 0)[1] = 0b10;
        uint32_t* e = in_ctx(d, 2);
        memcpy(e, out_ctx(d, 1), 32);
        e[1] = (e[1] & 0xFFFF) | (real << 16);
        command(c, d.in_phys, (T_EVALUATE << 10) | (slot << 24));
    }
    if (control(d, D_IN, 6, 0x0100, 0, 18)) { detach(c, port); return; }
    d.vendor = (uint16_t)(d.buf[8] | d.buf[9] << 8);
    d.product = (uint16_t)(d.buf[10] | d.buf[11] << 8);
    d.cls = d.buf[4];
    if (d.cls == 9) {
        d.kind = K_HUB;
        log("port %u: USB hub %04x:%04x (%s) - zarizeni za hubem zatim nejsou podporovana", port, d.vendor, d.product, SPEEDS[speed < 7 ? speed : 0]);
        return;
    }
    if (control(d, D_IN, 6, 0x0200, 0, 9)) { detach(c, port); return; }
    uint16_t total = (uint16_t)(d.buf[2] | d.buf[3] << 8);
    if (total > 2048) total = 2048;
    uint8_t config = d.buf[5];
    if (control(d, D_IN, 6, 0x0200, 0, total)) { detach(c, port); return; }

    // first HID boot interface with an interrupt IN endpoint
    uint8_t ep_addr = 0, interval = 0; uint16_t ep_mps = 0;
    bool in_hid = false;
    for (uint32_t off = 0; off + 2 <= total && d.buf[off];) {
        const uint8_t* x = d.buf + off;
        if (x[1] == 4 && !ep_addr) {
            in_hid = x[5] == 3 && x[6] == 1 && (x[7] == 1 || x[7] == 2);
            if (in_hid) { d.iface = x[2]; d.sub = x[6]; d.proto = x[7]; }
        } else if (x[1] == 5 && in_hid && !ep_addr && (x[2] & 0x80) && (x[3] & 3) == 3) {
            ep_addr = x[2]; ep_mps = (uint16_t)((x[4] | x[5] << 8) & 0x7FF); interval = x[6];
        }
        off += x[0];
    }
    if (!ep_addr) {
        d.kind = K_OTHER;
        log("port %u: %04x:%04x trida %02x - nepodporovane zarizeni", port, d.vendor, d.product, d.cls);
        return;
    }
    d.cls = 3;
    d.kind = d.proto == 1 ? K_KEYBOARD : K_MOUSE;
    if (control(d, 0, 9, config, 0, 0)) { log("port %u: SET_CONFIGURATION selhal", port); return; }
    control(d, D_CLASS | D_IFACE, 0x0B, 0, d.iface, 0);       // SET_PROTOCOL boot
    if (d.kind == K_KEYBOARD) control(d, D_CLASS | D_IFACE, 0x0A, 0, d.iface, 0);   // SET_IDLE: reports on change only

    d.dci = (uint8_t)((ep_addr & 0xF) * 2 + 1);
    if (!d.intr.init()) return;
    uint32_t ival;
    if (speed >= 3) ival = interval ? interval - 1 : 0;
    else { ival = 3; while ((1u << (ival + 1)) <= (uint32_t)interval * 8 && ival < 10) ival++; }
    if (ival > 15) ival = 15;
    clear_input(d);
    in_ctx(d, 0)[1] = 1u | (1u << d.dci);
    memcpy(in_ctx(d, 1), out_ctx(d, 0), 32);
    uint32_t* slot_ctx = in_ctx(d, 1);
    uint32_t entries = (slot_ctx[0] >> 27) & 0x1F;
    if (d.dci > entries) slot_ctx[0] = (slot_ctx[0] & ~(0x1Fu << 27)) | ((uint32_t)d.dci << 27);
    slot_ctx[3] = 0;
    uint32_t* e = in_ctx(d, d.dci + 1);
    e[0] = ival << 16;
    e[1] = (3 << 1) | (7 << 3) | ((uint32_t)ep_mps << 16);    // interrupt IN
    e[2] = (uint32_t)d.intr.phys | 1; e[3] = (uint32_t)(d.intr.phys >> 32);
    e[4] = ep_mps | ((uint32_t)ep_mps << 16);
    cc = command(c, d.in_phys, (T_CONFIGURE << 10) | (slot << 24));
    if (cc != CC_SUCCESS) { log("port %u: Configure Endpoint selhal (%u)", port, cc); return; }
    d.report_len = d.kind == K_KEYBOARD ? 8 : (ep_mps < 8 ? ep_mps : 8);
    d.active = true;
    queue_report(d);
    log("port %u: %s %04x:%04x, %s", port, d.kind == K_KEYBOARD ? "klavesnice" : "mys", d.vendor, d.product,
        SPEEDS[speed < 7 ? speed : 0]);
}

void scan_ports(Controller& c) {
    for (uint32_t p = 1; p <= c.ports; p++) {
        if (!c.changed[p]) continue;
        c.changed[p] = false;
        uint32_t v = portsc(c, p);
        port_set(c, p, v & P_CHANGES);                          // acknowledge
        bool attached = false;
        for (auto& d : devs) if (d.used && d.hc == &c && d.port == p) attached = true;
        if ((v & P_CCS) && !attached) enumerate(c, p);
        else if (!(v & P_CCS) && attached) detach(c, p);
    }
}

void worker(void*) {
    for (int i = 0; i < hc_count; i++) {
        sched::sleep_ms(50);                                    // power-good settle time after PP
        for (uint32_t p = 1; p <= hcs[i].ports; p++) hcs[i].changed[p] = true;
    }
    for (;;) {
        for (int i = 0; i < hc_count; i++) {
            process_events(hcs[i]);
            scan_ports(hcs[i]);
        }
        uint64_t now = timer::uptime_ms();
        for (auto& d : devs)
            if (d.used && d.active && d.repeat_key && now >= d.repeat_at) {
                key(USAGE[d.repeat_key], true);
                d.repeat_at = now + 33;
            }
        sched::sleep_ms(2);
    }
}

// ------------------------------------------------------------------ controller bring-up
// init runs before the scheduler: wait on the timer tick, not on sleep
void spin_ms(uint64_t ms) {
    uint64_t end = timer::uptime_ms() + ms + 1000 / timer::HZ;
    while (timer::uptime_ms() < end) asm volatile("pause");
}

void read_extended_caps(Controller& c) {
    uint32_t off = (r32(c.cap, 0x10) >> 16) << 2;
    for (int guard = 0; off && guard < 64; guard++) {
        uint32_t v = r32(c.cap, off);
        uint8_t id = v & 0xFF;
        if (id == 1) {                                          // USB legacy support: take over from the BIOS
            if (v & (1 << 16)) {
                w32(c.cap, off, v | (1 << 24));
                uint64_t end = timer::uptime_ms() + 1000;
                while ((r32(c.cap, off) & (1 << 16)) && timer::uptime_ms() < end) spin_ms(1);
                if (r32(c.cap, off) & (1 << 16)) log("BIOS USB neuvolnil, pokracuji");
            }
            uint32_t ctl = r32(c.cap, off + 4);                 // disable SMIs, clear their status
            w32(c.cap, off + 4, (ctl & ~0x0000E011u) | 0xE0000000u);
        } else if (id == 2) {                                   // supported protocol: which ports are USB 2 / 3
            uint8_t major = (uint8_t)(v >> 24);
            uint32_t ports = r32(c.cap, off + 8);
            uint32_t first = ports & 0xFF, count = (ports >> 8) & 0xFF;
            for (uint32_t p = first; p < first + count && p < 256; p++) c.major[p] = major;
        }
        uint32_t next = (v >> 8) & 0xFF;
        off = next ? off + (next << 2) : 0;
    }
}

bool bring_up(Controller& c, const pci::Device& dev) {
    c.pci = dev;
    pci::write16(dev, 0x04, (uint16_t)(pci::read16(dev, 0x04) | 0x6));
    uint64_t bar = pci::bar_address(dev, 0);
    if (!bar) return false;
    c.cap = (volatile uint8_t*)vmm::map_mmio(bar, 0x1000);
    uint32_t caplen = c.cap[0];
    uint32_t dboff = r32(c.cap, 0x14) & ~3u, rtsoff = r32(c.cap, 0x18) & ~0x1Fu;
    uint32_t hcs1 = r32(c.cap, 0x04), hcs2 = r32(c.cap, 0x08), hcc1 = r32(c.cap, 0x10);
    uint32_t slots = hcs1 & 0xFF;
    uint64_t size = dboff + 4 * 256;
    if (rtsoff + 0x40 > size) size = rtsoff + 0x40;
    if (0x400 + 0x10 * ((hcs1 >> 24) & 0xFF) + caplen > size) size = 0x400 + 0x10 * ((hcs1 >> 24) & 0xFF) + caplen;
    c.cap = (volatile uint8_t*)vmm::map_mmio(bar, size);
    c.op = c.cap + caplen;
    c.rt = c.cap + rtsoff;
    c.db = (volatile uint32_t*)(c.cap + dboff);
    c.ports = (hcs1 >> 24) & 0xFF;
    c.ctx = (hcc1 & 4) ? 64 : 32;
    c.slots = slots > MAX_DEV * 2 ? MAX_DEV * 2 : slots;

    read_extended_caps(c);

    // stop and reset
    w32(c.op, 0, r32(c.op, 0) & ~1u);
    for (int i = 0; i < 100 && !(r32(c.op, 4) & 1); i++) spin_ms(1);
    w32(c.op, 0, 2);
    spin_ms(2);
    uint64_t end = timer::uptime_ms() + 1000;
    while ((r32(c.op, 0) & 2) || (r32(c.op, 4) & (1 << 11))) {
        if (timer::uptime_ms() > end) { log("reset radice selhal"); return false; }
        spin_ms(1);
    }
    w32(c.op, 0x38, c.slots);

    uint64_t dcbaa = pmm::alloc_page();
    if (!dcbaa) return false;
    c.dcbaa = (volatile uint64_t*)pmm::phys_to_virt(dcbaa);
    uint32_t scratch = ((hcs2 >> 27) & 0x1F) | (((hcs2 >> 21) & 0x1F) << 5);
    if (scratch) {
        uint64_t arr = pmm::alloc_page();
        auto* a = (uint64_t*)pmm::phys_to_virt(arr);
        for (uint32_t i = 0; i < scratch && i < 512; i++) a[i] = pmm::alloc_page();
        c.dcbaa[0] = arr;
    }
    w64(c.op, 0x30, dcbaa);

    if (!c.cmd.init()) return false;
    w64(c.op, 0x18, c.cmd.phys | 1);

    c.ev_phys = pmm::alloc_page();
    uint64_t erst = pmm::alloc_page();
    if (!c.ev_phys || !erst) return false;
    c.ev = (volatile Trb*)pmm::phys_to_virt(c.ev_phys);
    c.ev_idx = 0; c.ev_cycle = 1;
    auto* seg = (volatile uint64_t*)pmm::phys_to_virt(erst);
    seg[0] = c.ev_phys; seg[1] = RING;
    w32(c.rt, 0x20 + 0x00, 1);                                  // IMAN: clear pending, interrupts off
    w32(c.rt, 0x20 + 0x08, 1);                                  // ERSTSZ
    w64(c.rt, 0x20 + 0x18, c.ev_phys);                          // ERDP
    w64(c.rt, 0x20 + 0x10, erst);                               // ERSTBA last

    if (!(hcc1 & 1) && (dcbaa >> 32)) log("radic neumi 64bitove adresy a pamet je nad 4 GiB");
    w32(c.op, 0, 1);                                            // run, no interrupts
    for (int i = 0; i < 100 && (r32(c.op, 4) & 1); i++) spin_ms(1);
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
        memset(&c, 0, sizeof(c));
        c.index = hc_count;
        if (bring_up(c, *d)) hc_count++;
    }
    if (hc_count) sched::spawn_kernel("usbd", worker, nullptr);
    return hc_count;
}

int controllers() { return hc_count; }

const char* speed_name(uint8_t s) { return SPEEDS[s < 7 ? s : 0]; }

int devices(DeviceInfo* out, int max) {
    int n = 0;
    for (auto& d : devs) {
        if (!d.used || n >= max) continue;
        out[n++] = {(uint8_t)d.hc->index, d.port, d.speed, d.slot, d.vendor, d.product, d.cls, d.sub, d.proto,
                    d.kind == K_KEYBOARD ? "klavesnice" : d.kind == K_MOUSE ? "mys" : d.kind == K_HUB ? "hub" : "nepodporovano",
                    d.reports};
    }
    return n;
}

}
