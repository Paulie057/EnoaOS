// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>
#include "../../../common/bootinfo.h"
#include "../../../common/platform_acpi.h"

// ACPI table discovery: MADT (CPUs, IOAPICs, IRQ overrides) and FADT (power off).
namespace acpi {

struct [[gnu::packed]] SdtHeader {
    char     signature[4];
    uint32_t length;
    uint8_t  revision;
    uint8_t  checksum;
    char     oem_id[6];
    char     oem_table_id[8];
    uint32_t oem_revision;
    uint32_t creator_id;
    uint32_t creator_revision;
};

struct IoApic   { uint8_t id; uint64_t phys; uint32_t gsi_base; };
struct Override { uint8_t source; uint32_t gsi; uint16_t flags; };   // ISA IRQ -> GSI

struct Info {
    char     oem[7];
    uint8_t  revision;
    uint64_t lapic_phys;
    uint32_t cpu_count;
    uint8_t  cpu_apic_ids[64];
    uint32_t ioapic_count;
    IoApic   ioapics[8];
    uint32_t override_count;
    Override overrides[16];
    bool     has_s5;
    platform_acpi::Power power;
    platform_acpi::FixedPower fixed_power;
    platform_acpi::Mcfg mcfg;
    uint32_t table_count;
    char     tables[32][5];
};

void init(const enoa::BootInfo* bi);
const Info& info();
const SdtHeader* find(const char sig[4]);

uint32_t isa_irq_to_gsi(uint8_t irq, uint16_t* flags_out);
[[noreturn]] void shutdown();
[[noreturn]] void reboot();
}
