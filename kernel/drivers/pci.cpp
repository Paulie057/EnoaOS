// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "pci.h"
#include "../arch/x86_64/cpu.h"
#include "../lib/spinlock.h"

namespace {
constexpr int MAX_DEV = 256;
pci::Device devices[MAX_DEV];
int n_devices;
unsigned n_omitted;
// Configuration mechanism #1 has one shared address latch (CF8).
// Hold this lock across the address and data port operations on every CPU.
SpinLock config_lock;

uint32_t cfg_addr(uint8_t bus, uint8_t slot, uint8_t func, uint8_t off) {
    return 0x80000000u | (bus << 16) | (slot << 11) | (func << 8) | (off & 0xFC);
}
uint32_t raw_read_locked(uint8_t bus, uint8_t slot, uint8_t func, uint8_t off) {
    cpu::outl(0xCF8, cfg_addr(bus, slot, func, off));
    return cpu::inl(0xCFC);
}
uint32_t raw_read(uint8_t bus, uint8_t slot, uint8_t func, uint8_t off) {
    SpinGuard guard(config_lock);
    return raw_read_locked(bus, slot, func, off);
}
uint32_t read_locked(const pci::Device& d, uint8_t off) {
    return raw_read_locked(d.bus, d.slot, d.func, off);
}
void write_word_locked(const pci::Device& d, uint8_t off, uint16_t value) {
    cpu::outl(0xCF8, cfg_addr(d.bus, d.slot, d.func, off));
    cpu::outw(uint16_t(0xCFC + (off & 2)), value);
}

void probe(uint8_t bus, uint8_t slot, uint8_t func) {
    uint32_t id = raw_read(bus, slot, func, 0);
    if ((id & 0xFFFF) == 0xFFFF) return;
    if(n_devices>=MAX_DEV){++n_omitted;return;}
    uint32_t cls = raw_read(bus, slot, func, 8);
    uint32_t hdr = raw_read(bus, slot, func, 0x0C);
    uint32_t irq = raw_read(bus, slot, func, 0x3C);
    devices[n_devices++] = {bus, slot, func, (uint16_t)id, (uint16_t)(id >> 16),
                            (uint8_t)(cls >> 24), (uint8_t)(cls >> 16), (uint8_t)(cls >> 8), (uint8_t)cls,
                            (uint8_t)((hdr >> 16) & 0x7F), (uint8_t)irq};
}
}

namespace pci {

void init() {
    n_devices=0;n_omitted=0;
    for (int bus = 0; bus < 256; bus++)
        for (int slot = 0; slot < 32; slot++) {
            uint32_t id = raw_read(bus, slot, 0, 0);
            if ((id & 0xFFFF) == 0xFFFF) continue;
            probe(bus, slot, 0);
            if ((raw_read(bus, slot, 0, 0x0C) >> 16) & 0x80)       // multi-function
                for (int f = 1; f < 8; f++) probe(bus, slot, f);
        }
}

int count() { return n_devices; }
unsigned omitted(){return n_omitted;}
const Device& get(int i) { return devices[i]; }

const Device* find_class(uint8_t cls, uint8_t sub, uint8_t prog_if, int nth) {
    for (int i = 0; i < n_devices; i++) {
        auto& d = devices[i];
        if (d.class_code == cls && d.subclass == sub && d.prog_if == prog_if && nth-- == 0) return &d;
    }
    return nullptr;
}

uint32_t read32(const Device& d, uint8_t off) { return raw_read(d.bus, d.slot, d.func, off); }
void write32(const Device& d, uint8_t off, uint32_t v) {
    SpinGuard guard(config_lock);
    cpu::outl(0xCF8, cfg_addr(d.bus, d.slot, d.func, off));
    cpu::outl(0xCFC, v);
}
uint16_t read16(const Device& d, uint8_t off) { return (uint16_t)(read32(d, off) >> ((off & 2) * 8)); }
void write16(const Device& d, uint8_t off, uint16_t v) {
    // A dword read-modify-write of the command register can clear W1C
    // status bits in the neighboring halfword. Use a real PCI word write.
    SpinGuard guard(config_lock);
    write_word_locked(d, off, v);
}

uint64_t bar_address(const Device& d, int bar) {
    SpinGuard guard(config_lock);
    uint32_t lo = read_locked(d, 0x10 + bar * 4);
    if (lo & 1) return lo & ~3u;                                  // I/O BAR
    uint64_t addr = lo & ~0xFu;
    if (((lo >> 1) & 3) == 2) addr |= (uint64_t)read_locked(d, 0x14 + bar * 4) << 32;   // 64-bit
    return addr;
}

void enable_bus_master(const Device& d) {
    SpinGuard guard(config_lock);
    const uint16_t command = uint16_t(read_locked(d, 0x04));
    write_word_locked(d, 0x04, command | (1 << 1) | (1 << 2)); // memory space + bus master
}

const char* class_name(uint8_t c, uint8_t s) {
    switch (c) {
    case 0x01:
        switch (s) { case 0x01: return "IDE radic"; case 0x06: return "SATA (AHCI)"; case 0x08: return "NVMe"; default: return "uloziste"; }
    case 0x02: return "sitova karta";
    case 0x03: return "graficka karta";
    case 0x04: return "multimedia";
    case 0x06:
        switch (s) { case 0x00: return "host bridge"; case 0x01: return "ISA bridge"; case 0x04: return "PCI bridge"; default: return "bridge"; }
    case 0x0C:
        switch (s) { case 0x03: return "USB radic"; case 0x05: return "SMBus"; default: return "seriova sbernice"; }
    default: return "jine";
    }
}

}
