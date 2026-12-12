// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>
#include "../../common/pci_caps.h"

namespace pci {

struct Device {
    uint8_t  bus, slot, func;
    uint16_t vendor, device;
    uint8_t  class_code, subclass, prog_if, revision;
    uint8_t  header_type;
    uint8_t  irq_line;
};

void init();                                   // enumerate all buses
int  count();
unsigned omitted(); // functions discovered beyond inventory capacity
const Device& get(int i);
const Device* find_class(uint8_t cls, uint8_t sub, uint8_t prog_if, int nth = 0);

uint32_t read32(const Device& d, uint8_t off);
void     write32(const Device& d, uint8_t off, uint32_t v);
uint16_t read16(const Device& d, uint8_t off);
void     write16(const Device& d, uint8_t off, uint16_t v);

pci_caps::Info capabilities(const Device& d); // read-only snapshot
uint64_t bar_address(const Device& d, int bar);   // memory BARs (handles 64-bit)
void     enable_bus_master(const Device& d);
const char* class_name(uint8_t cls, uint8_t sub);
}
