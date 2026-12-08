// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "elf.h"
#include "../mm/pmm.h"
#include "../lib/string.h"

namespace {

struct Ehdr {
    uint8_t  ident[16]; uint16_t type, machine; uint32_t version;
    uint64_t entry, phoff, shoff; uint32_t flags;
    uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
};
struct Phdr { uint32_t type, flags; uint64_t offset, vaddr, paddr, filesz, memsz, align; };

constexpr uint32_t PT_LOAD = 1, PF_X = 1, PF_W = 2;
constexpr uint64_t USER_MIN = 0x10000;

} // namespace

namespace elf {

bool load(vmm::AddressSpace* as, const uint8_t* data, uint64_t size, uint64_t* entry, const char** error,
          uint64_t* image_end) {
    uint64_t top = 0;
    auto fail = [&](const char* m) { *error = m; return false; };
    if (size < sizeof(Ehdr)) return fail("soubor je prilis maly");
    auto* eh = (const Ehdr*)data;
    if (memcmp(eh->ident, "\x7f" "ELF", 4) || eh->ident[4] != 2 || eh->machine != 0x3E)
        return fail("neni x86_64 ELF64");
    if (eh->type != 2) return fail("neni spustitelny ELF (ET_EXEC)");
    if (eh->phoff + (uint64_t)eh->phnum * eh->phentsize > size) return fail("poskozene program headers");

    for (int i = 0; i < eh->phnum; i++) {
        auto* ph = (const Phdr*)(data + eh->phoff + i * eh->phentsize);
        if (ph->type != PT_LOAD || !ph->memsz) continue;
        if (ph->vaddr < USER_MIN || ph->vaddr + ph->memsz > vmm::USER_TOP || ph->vaddr + ph->memsz < ph->vaddr)
            return fail("segment mimo uzivatelsky prostor");
        if (ph->offset + ph->filesz > size || ph->filesz > ph->memsz) return fail("poskozeny segment");

        uint64_t flags = vmm::USER | ((ph->flags & PF_W) ? vmm::WRITE : 0) | ((ph->flags & PF_X) ? 0 : vmm::NX);
        uint64_t start = ph->vaddr & ~0xFFFULL;
        uint64_t end   = (ph->vaddr + ph->memsz + 0xFFF) & ~0xFFFULL;
        if (end > top) top = end;
        for (uint64_t v = start; v < end; v += 4096) {
            uint64_t phys = vmm::translate(as, v);
            if (!phys) {
                phys = pmm::alloc_page();                       // zeroed -> .bss for free
                if (!phys || !vmm::map(as, v, phys, flags)) return fail("nedostatek pameti");
            } else {                                            // page shared by two segments: union of rights
                uint64_t merged = vmm::flags_of(as, v) | (flags & vmm::WRITE);
                if (!(flags & vmm::NX)) merged &= ~vmm::NX;
                vmm::map(as, v, phys, merged);
            }
            // copy the part of the file image that falls into this page
            uint64_t file_lo = ph->vaddr, file_hi = ph->vaddr + ph->filesz;
            uint64_t lo = v > file_lo ? v : file_lo;
            uint64_t hi = (v + 4096) < file_hi ? (v + 4096) : file_hi;
            if (lo < hi) memcpy((uint8_t*)pmm::phys_to_virt(phys) + (lo - v), data + ph->offset + (lo - ph->vaddr), hi - lo);
        }
    }
    *entry = eh->entry;
    if (image_end) *image_end = top;
    return true;
}

}
