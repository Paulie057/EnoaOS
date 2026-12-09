// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Host test of EnoaBoot's kernel ELF validation: the real kernel passes,
// every damaged variant is refused before anything would be loaded.
#include "../boot/elf_check.h"
#include <cstdio>
#include <cstring>
#include <vector>
#include <functional>

static int failures;
static void expect(const char* name, bool ok) { std::printf("  %s %s\n", ok ? "ok  " : "FAIL", name); failures += !ok; }

int main(int argc, char** argv) {
    if (argc < 2) { std::puts("usage: elf_check_test kernel.elf"); return 2; }
    std::FILE* f = std::fopen(argv[1], "rb");
    if (!f) { std::perror(argv[1]); return 2; }
    std::vector<uint8_t> k;
    for (int c; (c = std::fgetc(f)) != EOF;) k.push_back((uint8_t)c);
    std::fclose(f);
    elf::Image img;
    expect("real kernel accepted", !elf::check(k.data(), k.size(), img) && img.entry >= img.vmin && img.entry < img.vmax);

    auto eh = [](std::vector<uint8_t>& v) { return (elf::Ehdr*)v.data(); };
    auto ph = [&](std::vector<uint8_t>& v, int i) { return (elf::Phdr*)(v.data() + eh(v)->e_phoff + i * sizeof(elf::Phdr)); };
    auto first_load = [&](std::vector<uint8_t>& v, bool exec) {
        for (int i = 0; i < eh(v)->e_phnum; i++)
            if (ph(v, i)->p_type == elf::PT_LOAD && ph(v, i)->p_memsz && (bool)(ph(v, i)->p_flags & elf::PF_X) == exec) return i;
        return -1;
    };
    struct Case { const char* name; std::function<void(std::vector<uint8_t>&)> damage; };
    std::vector<Case> cases = {
        {"empty file", [](auto& v) { v.clear(); }},
        {"truncated header", [](auto& v) { v.resize(40); }},
        {"truncated after the headers", [](auto& v) { v.resize(4096); }},
        {"not ELF", [](auto& v) { v[1] = 'X'; }},
        {"32-bit class", [](auto& v) { v[4] = 1; }},
        {"big endian", [](auto& v) { v[5] = 2; }},
        {"wrong machine", [&](auto& v) { eh(v)->e_machine = 0xB7; }},
        {"shared object instead of executable", [&](auto& v) { eh(v)->e_type = 3; }},
        {"bad program header size", [&](auto& v) { eh(v)->e_phentsize = 32; }},
        {"no program headers", [&](auto& v) { eh(v)->e_phnum = 0; }},
        {"too many program headers", [&](auto& v) { eh(v)->e_phnum = 1000; }},
        {"program header table past the end", [&](auto& v) { eh(v)->e_phoff = v.size() - 10; }},
        {"program header offset overflows", [&](auto& v) { eh(v)->e_phoff = ~0ULL - 20; }},
        {"segment data past the end", [&](auto& v) { auto* p = ph(v, first_load(v, true)); p->p_filesz = v.size(); p->p_memsz = v.size() * 2; }},
        {"segment offset overflows", [&](auto& v) { ph(v, first_load(v, true))->p_offset = ~0ULL - 8; }},
        {"p_filesz > p_memsz", [&](auto& v) { auto* p = ph(v, first_load(v, true)); p->p_memsz = p->p_filesz ? p->p_filesz - 1 : 0; if (!p->p_memsz) p->p_filesz = 2, p->p_memsz = 1; }},
        {"segment address overflows", [&](auto& v) { auto* p = ph(v, first_load(v, true)); p->p_vaddr = ~0ULL - 0x100; }},
        {"segment in the lower half", [&](auto& v) { ph(v, first_load(v, true))->p_vaddr = 0x400000; }},
        {"bad alignment", [&](auto& v) { ph(v, first_load(v, true))->p_align = 3; }},
        {"overlapping segments", [&](auto& v) { int x = first_load(v, true), d = first_load(v, false); ph(v, d)->p_vaddr = ph(v, x)->p_vaddr; }},
        {"entry point outside any segment", [&](auto& v) { eh(v)->e_entry = 0xFFFFFFFFFFFF0000ULL; }},
        {"entry point in a data segment", [&](auto& v) { eh(v)->e_entry = ph(v, first_load(v, false))->p_vaddr; }},
        {"no loadable segment", [&](auto& v) { for (int i = 0; i < eh(v)->e_phnum; i++) if (ph(v, i)->p_type == elf::PT_LOAD) ph(v, i)->p_type = 4; }},
        {"image larger than 256 MiB", [&](auto& v) {              // grow the highest segment
            int top = -1;
            for (int i = 0; i < eh(v)->e_phnum; i++) if (ph(v, i)->p_type == elf::PT_LOAD && ph(v, i)->p_memsz && (top < 0 || ph(v, i)->p_vaddr > ph(v, top)->p_vaddr)) top = i;
            ph(v, top)->p_memsz = 300ULL << 20; }},
    };
    for (auto& c : cases) {
        auto v = k;
        c.damage(v);
        const char* why = elf::check(v.data(), v.size(), img);
        char label[160]; std::snprintf(label, sizeof label, "refused: %-36s -> %s", c.name, why ? why : "(accepted!)");
        expect(label, why != nullptr);
    }
    if (failures) { std::printf("%d failures\n", failures); return 1; }
    std::puts("PASS: kernel ELF validation");
    return 0;
}
