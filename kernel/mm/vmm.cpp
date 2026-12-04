// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "vmm.h"
#include "pmm.h"
#include "../arch/x86_64/cpu.h"
#include "../lib/string.h"
#include "../lib/sync.h"
#include "../panic.h"

extern "C" char __kernel_start[], __text_end[], __rodata_end[], __kernel_end[];

namespace {

constexpr uint64_t ADDR_MASK = 0x000FFFFFFFFFF000ULL;

vmm::AddressSpace kernel_as;
bool nx = false;
uint64_t mmio_next = vmm::MMIO_BASE;

inline uint64_t* table(uint64_t phys) { return (uint64_t*)pmm::phys_to_virt(phys & ADDR_MASK); }
inline void invlpg(uint64_t v) { asm volatile("invlpg (%0)" :: "r"(v) : "memory"); }

// Returns pointer to the level-1 entry for virt, optionally creating tables.
uint64_t* walk(uint64_t pml4_phys, uint64_t virt, bool create) {
    uint64_t* t = table(pml4_phys);
    bool user = virt < vmm::USER_TOP;
    for (int shift = 39; shift > 12; shift -= 9) {
        uint64_t& e = t[(virt >> shift) & 511];
        if (!(e & vmm::PRESENT)) {
            if (!create) return nullptr;
            uint64_t p = pmm::alloc_page();
            if (!p) return nullptr;
            e = p | vmm::PRESENT | vmm::WRITE | (user ? vmm::USER : 0);
        } else if (e & vmm::HUGE) {
            return nullptr;   // 2 MiB HHDM pages are not split
        }
        t = table(e);
    }
    return &t[(virt >> 12) & 511];
}


void free_level(uint64_t phys, int level) {
    uint64_t* t = table(phys);
    for (int i = 0; i < 512; i++) {
        if (!(t[i] & vmm::PRESENT)) continue;
        if (level == 1) pmm::free_page(t[i] & ADDR_MASK);   // leaf: user data page
        else            free_level(t[i] & ADDR_MASK, level - 1);
    }
    pmm::free_page(phys);
}

} // namespace

namespace vmm {

bool nx_supported() { return nx; }
AddressSpace* kernel_space() { return &kernel_as; }

void init(const enoa::BootInfo* bi) {
    uint32_t a, b, c, d;
    cpu::cpuid(0x80000001, a, b, c, d);
    if (d & (1u << 20)) { cpu::wrmsr(0xC0000080, cpu::rdmsr(0xC0000080) | (1u << 11)); nx = true; } // EFER.NXE

    uint64_t cr0; asm volatile("mov %%cr0, %0" : "=r"(cr0));
    asm volatile("mov %0, %%cr0" :: "r"(cr0 | (1u << 16)));   // CR0.WP: honour read-only in ring 0

    // New PML4: upper half only. The identity map from the bootloader disappears.
    uint64_t pml4 = pmm::alloc_page();
    KASSERT(pml4);
    uint64_t* np = table(pml4);
    uint64_t* op = table(bi->pml4_phys);
    for (int i = 256; i < 512; i++) {
        np[i] = op[i];
        if (!(np[i] & PRESENT)) {          // pre-create so every address space shares them
            uint64_t p = pmm::alloc_page();
            KASSERT(p);
            np[i] = p | PRESENT | WRITE;
        }
    }
    kernel_as.pml4_phys = pml4;

    // W^X for the kernel image: .text = R-X, .rodata = R--, .data/.bss = RW-
    for (uint64_t v = (uint64_t)__kernel_start; v < (uint64_t)__kernel_end; v += 4096) {
        uint64_t* pte = walk(pml4, v, false);
        KASSERT(pte);
        uint64_t phys = *pte & ADDR_MASK;
        uint64_t f = PRESENT;
        if (v >= (uint64_t)__rodata_end)      f |= WRITE | (nx ? NX : 0);
        else if (v >= (uint64_t)__text_end)   f |= nx ? NX : 0;
        *pte = phys | f;
    }

    asm volatile("mov %0, %%cr3" :: "r"(pml4) : "memory");
}

bool map(AddressSpace* as, uint64_t virt, uint64_t phys, uint64_t flags) {
    IrqGuard g;
    uint64_t* pte = walk(as->pml4_phys, virt, true);
    if (!pte) return false;
    if (!nx) flags &= ~NX;
    *pte = (phys & ADDR_MASK) | flags | PRESENT;
    invlpg(virt);
    return true;
}

uint64_t unmap(AddressSpace* as, uint64_t virt) {
    IrqGuard g;
    uint64_t* pte = walk(as->pml4_phys, virt, false);
    if (!pte || !(*pte & PRESENT)) return 0;
    uint64_t phys = *pte & ADDR_MASK;
    *pte = 0;
    invlpg(virt);
    return phys;
}

uint64_t translate(AddressSpace* as, uint64_t virt) {
    if (virt >= enoa::HHDM_BASE && virt < enoa::HHDM_BASE + (1ULL << 39)) return virt - enoa::HHDM_BASE;
    uint64_t* pte = walk(as->pml4_phys, virt, false);
    if (!pte || !(*pte & PRESENT)) return 0;
    return (*pte & ADDR_MASK) | (virt & 0xFFF);
}

uint64_t flags_of(AddressSpace* as, uint64_t virt) {
    uint64_t* pte = walk(as->pml4_phys, virt, false);
    if (!pte || !(*pte & PRESENT)) return 0;
    return *pte & ~ADDR_MASK;
}

bool is_user_range(AddressSpace* as, uint64_t virt, uint64_t len, bool write) {
    if (virt >= USER_TOP || len > USER_TOP - virt) return false;
    for (uint64_t p = virt & ~0xFFFULL; p < virt + len; p += 4096) {
        uint64_t* pte = walk(as->pml4_phys, p, false);
        if (!pte || !(*pte & PRESENT) || !(*pte & USER)) return false;
        if (write && !(*pte & WRITE)) return false;
    }
    return true;
}

void* map_mmio(uint64_t phys, uint64_t size) {
    uint64_t off = phys & 0xFFF;
    uint64_t pages = (off + size + 4095) / 4096;
    uint64_t virt;
    {
        IrqGuard g;
        virt = mmio_next;
        mmio_next += pages * 4096;
    }
    for (uint64_t i = 0; i < pages; i++)
        if (!map(&kernel_as, virt + i * 4096, (phys & ~0xFFFULL) + i * 4096, WRITE | PCD | PWT | NX))
            panic("map_mmio: chyba mapovani 0x%lx", phys);
    return (void*)(virt + off);
}

AddressSpace* create_user_space() {
    auto* as = new AddressSpace;
    as->pml4_phys = pmm::alloc_page();
    if (!as->pml4_phys) { delete as; return nullptr; }
    uint64_t* k = table(kernel_as.pml4_phys);
    uint64_t* u = table(as->pml4_phys);
    for (int i = 256; i < 512; i++) u[i] = k[i];
    return as;
}

void destroy_user_space(AddressSpace* as) {
    if (!as || as == &kernel_as) return;
    uint64_t* t = table(as->pml4_phys);
    for (int i = 0; i < 256; i++)
        if (t[i] & PRESENT) free_level(t[i] & ADDR_MASK, 3);
    pmm::free_page(as->pml4_phys);
    delete as;
}

void activate(AddressSpace* as) {
    if (cpu::read_cr3() != as->pml4_phys) asm volatile("mov %0, %%cr3" :: "r"(as->pml4_phys) : "memory");
}

}
