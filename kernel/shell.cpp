#include "shell.h"
#include "arch/x86_64/acpi.h"
#include "arch/x86_64/apic.h"
#include "arch/x86_64/cpu.h"
#include "drivers/console.h"
#include "drivers/keyboard.h"
#include "lib/print.h"
#include "lib/string.h"
#include "mm/heap.h"
#include "mm/pmm.h"
#include "mm/vmm.h"
#include "panic.h"
#include "proc/process.h"
#include "proc/syscall.h"
#include "sched/sched.h"
#include "sched/timer.h"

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
        if (c == 3)  { kprintf("^C\n"); buf[0] = 0; return 0; }                              // Ctrl+C
        if (c == 12) { console::clear(); prompt(); buf[len] = 0; kprintf("%s", buf); continue; } // Ctrl+L
        if (c == '\t' && len == 0 && history[0]) {                                            // Tab = last command
            for (len = 0; history[len] && len < max - 1; len++) buf[len] = history[len];
            buf[len] = 0; kprintf("%s", buf); continue;
        }
        if (c >= 32 && c < 127 && len < max - 1) { buf[len++] = c; kprintf("%c", c); }
    }
}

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

void err(const char* fmt, const char* a = "") { kset_color(color::RED); kprintf(fmt, a); kreset_color(); }

// ---------------------------------------------------------------- commands
void cmd_help(const char*);

void cmd_about(const char*) {
    kset_color(color::ORANGE); kprintf("EnoaOS 0.2 \"Genesis\""); kreset_color();
    kprintf(" - vyvojarsky OS od nuly, (c) EnoaSoft\n");
    kprintf("  bootloader : %s\n", boot->bootloader);
    kprintf("  kernel     : %lu KiB @ 0x%lx (phys 0x%lx)\n", boot->kernel_size / 1024, boot->kernel_virt, boot->kernel_phys);
    kprintf("  video      : %ux%u, %s\n", boot->fb.width, boot->fb.height, boot->fb.format == enoa::FB_RGBX ? "RGBX" : "BGRX");
    kprintf("  NX bit     : %s\n", vmm::nx_supported() ? "ano" : "ne");
    kprintf("  prepnuti   : %lu kontextu, %lu syscallu\n", sched::context_switches(), syscall::count());
}

void cmd_mem(const char*) {
    uint64_t total = pmm::total_bytes(), used = pmm::used_bytes(), free = pmm::free_bytes();
    kprintf("  fyzicka: celkem %lu MiB, pouzito %lu KiB, volne %lu MiB\n", total >> 20, used >> 10, free >> 20);
    int bar = 50, fill = total ? (int)(used * bar / total) : 0;
    if (used && !fill) fill = 1;
    kprintf("  [");
    kset_color(color::MAGENTA); for (int i = 0; i < fill; i++) kprintf("#");
    kset_color(color::GREY);    for (int i = fill; i < bar; i++) kprintf(".");
    kreset_color(); kprintf("]\n");
    auto h = heap::stats();
    kprintf("  heap   : namapovano %lu KiB, pouzito %lu B, volne %lu B, %lu bloku, %lu alokaci\n",
            h.mapped >> 10, h.used, h.free, h.blocks, h.allocations);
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
    kprintf("  CPU v systemu: %u (zatim bezi jen BSP), LAPIC timer %u tiku/ms\n",
            acpi::info().cpu_count, lapic::timer_ticks_per_ms());
}

void cmd_acpi(const char*) {
    auto& a = acpi::info();
    kprintf("  OEM %s, revize %u, LAPIC @ 0x%lx\n  tabulky:", a.oem, a.revision, a.lapic_phys);
    for (uint32_t i = 0; i < a.table_count; i++) kprintf(" %s", a.tables[i]);
    kprintf("\n  CPU APIC ID:");
    for (uint32_t i = 0; i < a.cpu_count; i++) kprintf(" %u", a.cpu_apic_ids[i]);
    kprintf("\n");
    for (uint32_t i = 0; i < a.ioapic_count; i++)
        kprintf("  IOAPIC id %u @ 0x%lx, GSI od %u\n", a.ioapics[i].id, a.ioapics[i].phys, a.ioapics[i].gsi_base);
    for (uint32_t i = 0; i < a.override_count; i++)
        kprintf("  override: IRQ %u -> GSI %u (flags 0x%x)\n", a.overrides[i].source, a.overrides[i].gsi, a.overrides[i].flags);
    kprintf("  ACPI vypnuti (S5): %s\n", a.has_s5 ? "podporovano" : "nenalezeno");
}

void cmd_uptime(const char*) {
    uint64_t s = timer::uptime_ms() / 1000;
    kprintf("  %lu:%02lu:%02lu (%lu tiku)\n", s / 3600, (s / 60) % 60, s % 60, timer::ticks());
}

void cmd_alloc(const char* arg) {
    uint64_t n = *arg ? parse_u64(arg) : 16;
    if (!n || n > 65536) { kprintf("  pouziti: alloc N   (1..65536)\n"); return; }
    uint64_t before = pmm::free_bytes();
    uint64_t p = pmm::alloc_pages(n);
    if (!p) { err("  nedostatek pameti\n"); return; }
    auto* v = (uint64_t*)pmm::phys_to_virt(p);
    for (uint64_t i = 0; i < n * 512; i++) v[i] = i ^ 0xE70A;
    bool ok = true;
    for (uint64_t i = 0; i < n * 512; i++) if (v[i] != (i ^ 0xE70A)) { ok = false; break; }
    kprintf("  %lu stranek @ phys 0x%lx, volne -%lu KiB, zapis/cteni: ", n, p, (before - pmm::free_bytes()) / 1024);
    kset_color(ok ? color::GREEN : color::RED); kprintf(ok ? "OK\n" : "CHYBA\n"); kreset_color();
    pmm::free_pages(p, n);
}

void cmd_heaptest(const char*) {
    constexpr int N = 200;
    void* ptrs[N];
    uint64_t seed = timer::ticks() * 2654435761ULL + 1;
    auto rnd = [&]() { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return seed; };
    for (int round = 0; round < 20; round++) {
        for (int i = 0; i < N; i++) { size_t sz = rnd() % 4000 + 1; ptrs[i] = kmalloc(sz); memset(ptrs[i], i, sz); }
        for (int i = 0; i < N; i += 2) kfree(ptrs[i]);
        for (int i = 0; i < N; i += 2) ptrs[i] = kmalloc(rnd() % 9000 + 1);
        for (int i = 0; i < N; i++) kfree(ptrs[i]);
    }
    bool ok = heap::check();
    auto h = heap::stats();
    kprintf("  8000 alokaci/uvolneni, integrita: ");
    kset_color(ok ? color::GREEN : color::RED); kprintf(ok ? "OK" : "CHYBA"); kreset_color();
    kprintf(", %lu bloku po slouceni, %lu aktivnich alokaci\n", h.blocks, h.allocations);
}

void cmd_peek(const char* arg) {
    if (!*arg) { kprintf("  pouziti: peek 0xADRESA\n"); return; }
    uint64_t a = parse_u64(arg);
    if (!vmm::translate(vmm::kernel_space(), a)) { err("  adresa neni namapovana\n"); return; }
    kprintf("  [%016lx] = %016lx\n", a, *(volatile uint64_t*)a);
}

void print_thread(Thread* t, void*) {
    kset_color(t->state == ThreadState::Running ? color::GREEN : color::WHITE);
    char who[16] = "kernel";
    if (t->proc) ksnprintf(who, sizeof(who), "pid %d", t->proc->pid);
    kprintf("  %4lu  %-12s %-9s %-8s %8lu ms\n", t->id, t->name, sched::state_name(t->state), who,
            t->cpu_ticks * (1000 / timer::HZ));
}

void cmd_ps(const char*) {
    kset_color(color::GREY); kprintf("   TID  JMENO        STAV      VLASTNIK      CPU\n");
    sched::for_each(print_thread, nullptr);
    kreset_color();
}

void cmd_ls(const char*) {
    int n; auto* p = process::programs(&n);
    for (int i = 0; i < n; i++) {
        kset_color(color::CYAN); kprintf("  %-10s", p[i].name);
        kset_color(color::GREY); kprintf("%5lu B  %s\n", p[i].size, p[i].desc);
    }
    kreset_color();
}

void run_program(const char* name, bool background) {
    if (!*name) { kprintf("  pouziti: %s PROGRAM   (seznam: ls)\n", background ? "bg" : "run"); return; }
    const char* e = nullptr;
    Process* p = process::spawn(name, background, &e);
    if (!p) { err("  nelze spustit: %s\n", e); return; }
    if (background) { kprintf("  [%d] %s bezi na pozadi\n", p->pid, p->name); return; }
    process::set_foreground(p);
    int code = process::wait(p);
    if (code == -130) kprintf("^C\n");
    kset_color(color::GREY); kprintf("  [%s skoncil s kodem %d]\n", name, code); kreset_color();
}

void cmd_kill(const char* arg) {
    Process* p = process::find((int)parse_u64(arg));
    if (!p || p->exited) { err("  proces nenalezen\n"); return; }
    process::request_kill(p);
    kprintf("  signal odeslan procesu %d (%s)\n", p->pid, p->name);
}

struct Cmd { const char* name; void (*fn)(const char*); const char* desc; };
const Cmd CMDS[] = {
    {"help",     cmd_help,     "tento seznam"},
    {"about",    cmd_about,    "informace o systemu"},
    {"ls",       cmd_ls,       "seznam programu"},
    {"run",      [](const char* a) { run_program(a, false); }, "spust program (Ctrl+C ukonci)"},
    {"bg",       [](const char* a) { run_program(a, true); },  "spust program na pozadi"},
    {"ps",       cmd_ps,       "bezici thready a procesy"},
    {"kill",     cmd_kill,     "ukonci proces podle PID"},
    {"mem",      cmd_mem,      "vyuziti pameti a heapu"},
    {"memmap",   cmd_memmap,   "mapa pameti od bootloaderu"},
    {"cpu",      cmd_cpu,      "informace o procesoru"},
    {"acpi",     cmd_acpi,     "ACPI tabulky, APIC, IRQ"},
    {"uptime",   cmd_uptime,   "doba behu"},
    {"alloc",    cmd_alloc,    "test PMM: alokuj a uvolni N stranek"},
    {"heaptest", cmd_heaptest, "zatezovy test kmalloc/kfree"},
    {"peek",     cmd_peek,     "precti 8 B z virtualni adresy"},
    {"echo",     [](const char* a) { kprintf("%s\n", a); }, "vypis text"},
    {"clear",    [](const char*) { console::clear(); }, "vycisti obrazovku (Ctrl+L)"},
    {"int3",     [](const char*) { asm volatile("int3"); kprintf("  ...a jsme zpet v shellu.\n"); }, "test breakpointu"},
    {"crash",    [](const char*) { *(volatile uint64_t*)0x10 = 1; }, "NULL zapis v kernelu (panic)"},
    {"reboot",   [](const char*) { acpi::reboot(); }, "restart"},
    {"shutdown", [](const char*) { kprintf("  vypinam...\n"); acpi::shutdown(); }, "vypnuti pres ACPI"},
};

void cmd_help(const char*) {
    for (auto& c : CMDS) {
        kset_color(color::CYAN); kprintf("  %-10s", c.name);
        kset_color(color::GREY); kprintf("%s\n", c.desc);
    }
    kreset_color();
}

} // namespace

namespace shell {

void run(const enoa::BootInfo* bi) {
    boot = bi;
    kprintf("\nNapis ");
    kset_color(color::CYAN); kprintf("help"); kreset_color();
    kprintf(" pro prikazy, ");
    kset_color(color::CYAN); kprintf("ls"); kreset_color();
    kprintf(" pro programy.\n\n");

    char line[LINE_MAX];
    for (;;) {
        prompt();
        if (!read_line(line, LINE_MAX) || !line[0]) continue;
        memcpy(history, line, LINE_MAX);
        const char* arg = split(line);
        bool found = false;
        for (auto& c : CMDS) if (!strcmp(line, c.name)) { c.fn(arg); found = true; break; }
        if (!found) err("  neznamy prikaz: %s\n", line);
    }
}

}
