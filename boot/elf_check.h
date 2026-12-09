// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
//
// Validation of the kernel ELF before EnoaBoot allocates memory or copies
// anything. Pure code with no firmware calls, so tests/elf_check_test.cpp
// runs the same checks on the host.
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace elf {

struct Ehdr {
    uint8_t  e_ident[16]; uint16_t e_type, e_machine; uint32_t e_version;
    uint64_t e_entry, e_phoff, e_shoff; uint32_t e_flags;
    uint16_t e_ehsize, e_phentsize, e_phnum, e_shentsize, e_shnum, e_shstrndx;
};
struct Phdr {
    uint32_t p_type, p_flags; uint64_t p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_align;
};
static_assert(sizeof(Ehdr) == 64 && sizeof(Phdr) == 56, "ELF64 layout");

constexpr uint32_t PT_LOAD = 1;
constexpr uint32_t PF_X = 1;
constexpr uint16_t ET_EXEC = 2;
constexpr uint16_t EM_X86_64 = 0x3E;
constexpr uint64_t KERNEL_MIN = 0xFFFF800000000000ULL;   // higher half
constexpr uint64_t MAX_IMAGE  = 256ULL << 20;            // loaded span of the kernel
constexpr uint16_t MAX_PHDRS  = 64;

struct Image { uint64_t vmin, vmax, entry; };

// a + b without wrapping; false on overflow
inline bool add(uint64_t a, uint64_t b, uint64_t& out) { out = a + b; return out >= a; }

// Returns nullptr when the file is a loadable kernel, otherwise the reason
// (ASCII, Czech like the rest of the loader). Fills `img` on success.
inline const char* check(const uint8_t* file, uint64_t size, Image& img) {
    if (!file || size < sizeof(Ehdr)) return "kernel.elf je neuplny (chybi hlavicka ELF)";
    Ehdr eh;
    for (size_t i = 0; i < sizeof(eh); i++) ((uint8_t*)&eh)[i] = file[i];
    if (eh.e_ident[0] != 0x7f || eh.e_ident[1] != 'E' || eh.e_ident[2] != 'L' || eh.e_ident[3] != 'F')
        return "kernel.elf neni soubor ELF";
    if (eh.e_ident[4] != 2 || eh.e_ident[5] != 1 || eh.e_ident[6] != 1 || eh.e_machine != EM_X86_64 || eh.e_version != 1)
        return "kernel.elf neni x86_64 ELF64 (little endian, verze 1)";
    if (eh.e_type != ET_EXEC) return "kernel.elf neni spustitelny soubor (ET_EXEC)";
    if (eh.e_ehsize != sizeof(Ehdr) || eh.e_phentsize != sizeof(Phdr)) return "kernel.elf ma neplatne velikosti hlavicek";
    if (!eh.e_phnum || eh.e_phnum > MAX_PHDRS) return "kernel.elf ma neplatny pocet segmentu";
    uint64_t table_end;
    if (!add(eh.e_phoff, (uint64_t)eh.e_phnum * sizeof(Phdr), table_end) || table_end > size || eh.e_phoff < sizeof(Ehdr))
        return "tabulka segmentu lezi mimo kernel.elf";

    uint64_t vmin = ~0ULL, vmax = 0; int loads = 0; bool entry_ok = false;
    for (uint16_t i = 0; i < eh.e_phnum; i++) {
        Phdr ph;
        for (size_t k = 0; k < sizeof(ph); k++) ((uint8_t*)&ph)[k] = file[eh.e_phoff + i * sizeof(Phdr) + k];
        if (ph.p_type != PT_LOAD) continue;
        if (!ph.p_memsz) continue;
        uint64_t file_end, mem_end;
        if (ph.p_filesz > ph.p_memsz) return "segment ma vic dat v souboru nez v pameti (p_filesz > p_memsz)";
        if (!add(ph.p_offset, ph.p_filesz, file_end) || file_end > size) return "segment saha za konec kernel.elf";
        if (!add(ph.p_vaddr, ph.p_memsz, mem_end)) return "adresa segmentu pretece";
        if (ph.p_vaddr < KERNEL_MIN) return "segment neni v horni polovine adresniho prostoru";
        if (ph.p_align > 1 && (ph.p_align & (ph.p_align - 1))) return "segment ma neplatne zarovnani";
        // no overlap with earlier PT_LOAD segments
        for (uint16_t j = 0; j < i; j++) {
            Phdr q;
            for (size_t k = 0; k < sizeof(q); k++) ((uint8_t*)&q)[k] = file[eh.e_phoff + j * sizeof(Phdr) + k];
            if (q.p_type != PT_LOAD || !q.p_memsz) continue;
            if (ph.p_vaddr < q.p_vaddr + q.p_memsz && q.p_vaddr < mem_end) return "segmenty se prekryvaji";
        }
        if (ph.p_vaddr < vmin) vmin = ph.p_vaddr;
        if (mem_end > vmax) vmax = mem_end;
        if ((ph.p_flags & PF_X) && eh.e_entry >= ph.p_vaddr && eh.e_entry < mem_end) entry_ok = true;
        loads++;
    }
    if (!loads) return "kernel.elf nema zadny nacitany segment";
    vmin &= ~0xFFFULL;
    if (vmax > ~0xFFFULL) return "adresa segmentu pretece";
    vmax = (vmax + 0xFFF) & ~0xFFFULL;
    if (vmax - vmin > MAX_IMAGE) return "kernel je prilis velky (nad 256 MiB)";
    if (!entry_ok) return "vstupni bod neni ve spustitelnem segmentu";
    img = Image{vmin, vmax, eh.e_entry};
    return nullptr;
}

} // namespace elf
