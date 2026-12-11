// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include "../../common/ewcl_console.h"
#include "../../common/pe_layout.h"
#include "../mm/pmm.h"
#include "../mm/vmm.h"
#include "../lib/string.h"

// The caller owns a fresh user address space and destroys it on failure.
namespace ewcl {
inline bool load(vmm::AddressSpace* as,const uint8_t* file,uint64_t size,
                 uint64_t& entry,uint64_t& end,const char** error){
    auto fail=[&](const char* reason){if(error)*error=reason;return false;};
    pe_image::Image img;
    if(!pe_image::validate(file,size,img,error))return false;
    if(img.abi!=pe_image::Abi::I386||img.subsystem!=3)
        return fail("EWCL: pouze PE32 konzolove aplikace");
    constexpr unsigned allowed=(1u<<1)|(1u<<5)|(1u<<12); // imports, relocs, IAT
    if(img.directory_mask&~allowed)
        return fail("EWCL: nepodporovane PE adresare");
    if(img.base>=STUB_BASE||img.image_size>STUB_BASE-img.base)
        return fail("EWCL: obraz koliduje s runtime");
    unsigned count=0;bool supported=true;
    auto valid_slot=[&](uint32_t rva){
        for(unsigned i=0;i<img.count;i++){
            auto s=pe_image::section(file,img,i);
            if(!(s.flags&pe_layout::X)&&rva>=s.va&&pe_image::span(rva-s.va,4,s.raw_size))return true;
        }
        return false;
    };
    if(!pe_imports::scan(file,size,[&](const pe_imports::Symbol& s){
        if(resolve(s)<0||!valid_slot(s.iat_rva))supported=false;
    },count,error))return false;
    if(!supported)return fail("EWCL: nepodporovany import nebo IAT");
    pe_layout::Result result;
    if(!pe_layout::build(file,size,false,[&](uint64_t va,uint32_t flags,const uint8_t* src,unsigned n){
        if(vmm::translate(as,va))return false;
        uint64_t phys=pmm::alloc_page();if(!phys)return false;
        if(n)memcpy(pmm::phys_to_virt(phys),src,n);
        uint64_t perm=vmm::USER|((flags&pe_layout::W)?vmm::WRITE:0)|((flags&pe_layout::X)?0:vmm::NX);
        if(!vmm::map(as,va,phys,perm)){pmm::free_page(phys);return false;}
        return true;
    },[](uint64_t,unsigned,uint64_t){return false;},result,error))return false;
    if(vmm::translate(as,STUB_BASE))return fail("EWCL: runtime kolize");
    uint64_t phys=pmm::alloc_page();if(!phys)return fail("EWCL: nedostatek pameti");
    make_stubs((uint8_t*)pmm::phys_to_virt(phys));
    if(!vmm::map(as,STUB_BASE,phys,vmm::USER)){pmm::free_page(phys);return fail("EWCL: runtime mapovani selhalo");}
    bool patched=true;
    if(!pe_imports::scan(file,size,[&](const pe_imports::Symbol& s){
        auto index=resolve(s);
        auto slot=vmm::translate(as,img.base+s.iat_rva);
        if(index<0||!slot){patched=false;return;}
        put32((uint8_t*)pmm::phys_to_virt(slot),uint32_t(STUB_BASE+unsigned(index)*SLOT));
    },count,error))return false;
    if(!patched)return fail("EWCL: IAT mapovani selhalo");
    entry=result.entry;end=img.base+img.image_size;return true;
}
}
