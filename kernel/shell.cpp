#include "shell.h"
#include "arch/x86_64/cpu.h"
#include "arch/x86_64/pic.h"
#include "drivers/console.h"
#include "drivers/keyboard.h"
#include "lib/print.h"
#include "lib/string.h"
#include "mm/pmm.h"
#include "panic.h"

namespace {

const enoa::BootInfo* boot;

constexpr int LINE_MAX = 128;
char history[LINE_MAX];

void prompt() {
    kset_color(color::GREEN);   kprintf("root");
    kset_color(color::GREY);    kprintf("@");
    kset_color(color::BLUE);    kprintf("enoaos");
    kset_color(color::WHITE);   kprintf(" > ");
}

int read_line(char* buf, int max) {
    int len = 0;
    for (;;) {
        console::draw_cursor(true);
        char c = keyboard::getchar();
        console::draw_cursor(false);
        if (c == '\n') { kprintf("\n"); buf[len] = 0; return len; }
        if (c == '\b') { if (len) { len--; kprintf("\b"); } continue; }
        if (c == 3) { kprintf("^C\n"); buf[0] = 0; return 0; }           // Ctrl+C
        if (c == 12) { console::clear(); prompt(); buf[len] = 0; kprintf("%s", buf); continue; } // Ctrl+L
        if (c == '\t' && len == 0 && history[0]) {                        // Tab = previous command
            for (len = 0; history[len] && len < max - 1; len++) buf[len] = history[len];
            buf[len] = 0; kprintf("%s", buf); continue;
        }
        if (c >= 32 && c < 127 && len < max - 1) { buf[len++] = c; kprintf("%c", c); }
    }
}

// split "cmd arg" -> cmd, arg (arg may be "")
const char* split(char* line) {
    char* p = line;
    while (*p && *p != ' ') p++;
    if (!*p) return p;
    *p++ = 0;
    while (*p == ' ') p++;
    return p;
}

uint64_t parse_u64(const char* s) {
    uint64_t v = 0; int base = 10;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) { base = 16; s += 2; }
    for (; *s; s++) {
        int d;
        if (*s >= '0' && *s <= '9') d = *s - '0';
        else if ((*s | 0x20) >= 'a' && (*s | 0x20) <= 'f' && base == 16) d = (*s | 0x20) - 'a' + 10;
        else break;
        v = v * base + d;
    }
    return v;
}

// ---------------------------------------------------------------- commands
void cmd_help(const char*) {
    struct { const char* name; const char* desc; } cmds[] = {
        {"help",     "tento seznam"},
        {"clear",    "vycisti obrazovku (Ctrl+L)"},
        {"about",    "informace o systemu"},
        {"mem",      "vyuziti fyzicke pameti"},
        {"memmap",   "mapa pameti od bootloaderu"},
        {"cpu",      "informace o procesoru"},
        {"uptime",   "doba behu"},
        {"alloc N",  "test PMM: alokuj a uvolni N stranek"},
        {"peek ADR", "precti 8 B z virtualni adresy"},
        {"echo TXT", "vypis text"},
        {"int3",     "test breakpoint vyjimky (pokracuje)"},
        {"crash",    "vyvolej page fault (test panic obrazovky)"},
        {"reboot",   "restart"},
    };
    for (auto& c : cmds) {
        kset_color(color::CYAN); kprintf("  %-10s", c.name);
        kset_color(color::GREY); kprintf("%s\n", c.desc);
    }
    kreset_color();
}

void cmd_about(const char*) {
    kset_color(color::ORANGE);
    kprintf("EnoaOS 0.1 \"Genesis\"");
    kreset_color();
    kprintf(" - hobby OS od nuly, (c) EnoaSoft\n");
    kprintf("  bootloader : %s\n", boot->bootloader);
    kprintf("  kernel     : %lu KiB @ 0x%lx (phys 0x%lx)\n", boot->kernel_size / 1024, boot->kernel_virt, boot->kernel_phys);
    kprintf("  video      : %ux%u, pitch %u, %s\n", boot->fb.width, boot->fb.height, boot->fb.pitch,
            boot->fb.format == enoa::FB_RGBX ? "RGBX" : "BGRX");
    kprintf("  ACPI RSDP  : 0x%lx\n", boot->rsdp_phys);
    kprintf("  HHDM       : 0x%lx\n", boot->hhdm_base);
}

void cmd_mem(const char*) {
    uint64_t total = pmm::total_bytes(), used = pmm::used_bytes(), free = pmm::free_bytes();
    kprintf("  celkem: %lu MiB   pouzito: %lu KiB   volne: %lu MiB\n", total >> 20, used >> 10, free >> 20);
    int bar = 50, fill = total ? (int)(used * bar / total) : 0;
    if (used && !fill) fill = 1;
    kprintf("  [");
    kset_color(color::MAGENTA); for (int i = 0; i < fill; i++) kprintf("#");
    kset_color(color::GREY);    for (int i = fill; i < bar; i++) kprintf(".");
    kreset_color(); kprintf("]\n");
}

void cmd_memmap(const char*) {
    static const char* names[] = {"?", "usable", "reserved", "acpi-reclaim", "acpi-nvs", "kernel"};
    auto* r = (const enoa::MemRegion*)boot->mem_regions;
    for (uint64_t i = 0; i < boot->mem_count; i++) {
        uint32_t t = r[i].type <= 5 ? r[i].type : 0;
        kset_color(t == enoa::MEM_USABLE ? color::GREEN : t == enoa::MEM_KERNEL ? color::ORANGE : color::GREY);
        kprintf("  %016lx - %016lx  %-12s %8lu KiB\n", r[i].base, r[i].base + r[i].length, names[t], r[i].length / 1024);
    }
    kreset_color();
}

void cmd_cpu(const char*) {
    uint32_t a, b, c, d;
    char vendor[13];
    cpu::cpuid(0, a, b, c, d);
    memcpy(vendor, &b, 4); memcpy(vendor + 4, &d, 4); memcpy(vendor + 8, &c, 4); vendor[12] = 0;
    char brand[49] = {0};
    cpu::cpuid(0x80000000, a, b, c, d);
    if (a >= 0x80000004) {
        for (uint32_t i = 0; i < 3; i++) {
            cpu::cpuid(0x80000002 + i, a, b, c, d);
            memcpy(brand + i * 16, &a, 4); memcpy(brand + i * 16 + 4, &b, 4);
            memcpy(brand + i * 16 + 8, &c, 4); memcpy(brand + i * 16 + 12, &d, 4);
        }
    }
    cpu::cpuid(1, a, b, c, d);
    kprintf("  vendor : %s\n  model  : %s\n", vendor, brand[0] ? brand : "(nezname)");
    kprintf("  family %u, model %u, stepping %u\n", (a >> 8) & 0xF, (a >> 4) & 0xF, a & 0xF);
    kprintf("  flagy  :%s%s%s%s%s%s\n", (d & (1 << 25)) ? " sse" : "", (d & (1 << 26)) ? " sse2" : "",
            (c & 1) ? " sse3" : "", (c & (1 << 19)) ? " sse4.1" : "", (c & (1 << 28)) ? " avx" : "",
            (d & (1 << 9)) ? " apic" : "");
}

void cmd_uptime(const char*) {
    uint64_t s = pit::ticks() / pit::HZ;
    kprintf("  %lu:%02lu:%02lu (%lu tiku)\n", s / 3600, (s / 60) % 60, s % 60, pit::ticks());
}

void cmd_alloc(const char* arg) {
    uint64_t n = *arg ? parse_u64(arg) : 16;
    if (!n || n > 65536) { kprintf("  pouziti: alloc N   (1..65536)\n"); return; }
    uint64_t before = pmm::free_bytes();
    uint64_t p = pmm::alloc_pages(n);
    if (!p) { kset_color(color::RED); kprintf("  nedostatek pameti\n"); kreset_color(); return; }
    auto* v = (uint64_t*)pmm::phys_to_virt(p);
    for (uint64_t i = 0; i < n * 512; i++) v[i] = i ^ 0xE70A;
    bool ok = true;
    for (uint64_t i = 0; i < n * 512; i++) if (v[i] != (i ^ 0xE70A)) { ok = false; break; }
    kprintf("  %lu stranek @ phys 0x%lx, volne -%lu KiB, zapis/cteni: ", n, p, (before - pmm::free_bytes()) / 1024);
    kset_color(ok ? color::GREEN : color::RED); kprintf(ok ? "OK\n" : "CHYBA\n"); kreset_color();
    pmm::free_pages(p, n);
    kprintf("  uvolneno, volne: %lu KiB\n", pmm::free_bytes() / 1024);
}

void cmd_peek(const char* arg) {
    if (!*arg) { kprintf("  pouziti: peek 0xADRESA\n"); return; }
    uint64_t a = parse_u64(arg);
    kprintf("  [%016lx] = %016lx\n", a, *(volatile uint64_t*)a);
}

void cmd_reboot(const char*) {
    kprintf("  restartuji...\n");
    while (cpu::inb(0x64) & 2) {}
    cpu::outb(0x64, 0xFE);                     // 8042 reset line
    cpu::halt_forever();
}

void on_second() {
    uint64_t s = pit::ticks() / pit::HZ;
    char right[64];
    ksnprintf(right, sizeof(right), "RAM %lu/%lu MiB  |  %02lu:%02lu:%02lu",
              pmm::used_bytes() >> 20, pmm::total_bytes() >> 20, s / 3600, (s / 60) % 60, s % 60);
    console::set_status("EnoaOS 0.1", right);
}

} // namespace

namespace shell {

void run(const enoa::BootInfo* bi) {
    boot = bi;
    on_second();
    pit::set_second_hook(on_second);

    kprintf("\nNapis ");
    kset_color(color::CYAN); kprintf("help"); kreset_color();
    kprintf(" pro seznam prikazu.\n\n");

    struct Cmd { const char* name; void (*fn)(const char*); };
    static const Cmd cmds[] = {
        {"help", cmd_help}, {"about", cmd_about}, {"mem", cmd_mem}, {"memmap", cmd_memmap},
        {"cpu", cmd_cpu}, {"uptime", cmd_uptime}, {"alloc", cmd_alloc}, {"peek", cmd_peek},
        {"reboot", cmd_reboot},
        {"clear", [](const char*) { console::clear(); }},
        {"echo",  [](const char* a) { kprintf("%s\n", a); }},
        {"int3",  [](const char*) { asm volatile("int3"); kprintf("  ...a jsme zpet v shellu.\n"); }},
        {"crash", [](const char*) { *(volatile uint64_t*)0xDEADBEEF000ULL = 1; }},
    };

    char line[LINE_MAX];
    for (;;) {
        prompt();
        if (!read_line(line, LINE_MAX) || !line[0]) continue;
        memcpy(history, line, LINE_MAX);
        const char* arg = split(line);
        bool found = false;
        for (auto& c : cmds) if (!strcmp(line, c.name)) { c.fn(arg); found = true; break; }
        if (!found) {
            kset_color(color::RED); kprintf("  neznamy prikaz: %s\n", line); kreset_color();
        }
    }
}

}
