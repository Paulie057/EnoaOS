// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "elf.h"
#include "../../common/elf_image.h"
#include "../mm/pmm.h"
#include "../lib/string.h"

namespace {

constexpr uint32_t PT_LOAD=1, PF_X=1, PF_W=2;

} // namespace

namespace elf {

bool load(vmm::AddressSpace* as, const uint8_t* data, uint64_t size, uint64_t* entry, const char** error,
          uint64_t* image_end,bool allow32) {
    uint64_t top = 0;
    auto fail = [&](const char* m) { if(error)*error=m; return false; };
    elf_image::Image img;
    // Validate the entire header table before the first page allocation.
    if(!elf_image::validate(data,size,img,error))return false;
    if(img.abi==elf_image::Abi::I386&&!allow32)return fail("ELF32: pouzij experimentalni run32");
    if(img.abi==elf_image::Abi::I386){
        for(unsigned i=0;i<img.phnum;i++){
            auto s=elf_image::segment(data,img,i);
            if(s.type==PT_LOAD&&s.memsz&&(s.vaddr+s.memsz>0xBFEFF000ULL))return fail("ELF32 koliduje se zasobnikem");
        }
    }
    for(unsigned i=0;i<img.phnum;i++){
        auto segment=elf_image::segment(data,img,i);
        const auto* ph=&segment;
        if(ph->type!=PT_LOAD||!ph->memsz)continue;

        uint64_t flags = vmm::USER | ((ph->flags & PF_W) ? vmm::WRITE : 0) | ((ph->flags & PF_X) ? 0 : vmm::NX);
        uint64_t start = ph->vaddr & ~0xFFFULL;
        uint64_t end   = (ph->vaddr + ph->memsz + 0xFFF) & ~0xFFFULL;
        if (end > top) top = end;
        for (uint64_t v = start; v < end; v += 4096) {
            uint64_t phys = vmm::translate(as, v);
            if (!phys) {
                phys = pmm::alloc_page();                       // zeroed -> .bss for free
                if(!phys)return fail("nedostatek pameti");
                if(!vmm::map(as,v,phys,flags)){pmm::free_page(phys);return fail("nedostatek pameti");}
            } else {                                            // page shared by two segments: union of rights
                uint64_t merged = vmm::flags_of(as, v) | (flags & vmm::WRITE);
                if (!(flags & vmm::NX)) merged &= ~vmm::NX;
                if(!vmm::map(as,v,phys,merged))return fail("nelze aktualizovat prava segmentu");
            }
            // copy the part of the file image that falls into this page
            uint64_t file_lo = ph->vaddr, file_hi = ph->vaddr + ph->filesz;
            uint64_t lo = v > file_lo ? v : file_lo;
            uint64_t hi = (v + 4096) < file_hi ? (v + 4096) : file_hi;
            if (lo < hi) memcpy((uint8_t*)pmm::phys_to_virt(phys) + (lo - v), data + ph->offset + (lo - ph->vaddr), hi - lo);
        }
    }
    *entry = img.entry;
    if (image_end) *image_end = top;
    return true;
}

}
