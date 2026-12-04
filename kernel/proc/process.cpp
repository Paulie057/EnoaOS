#include "process.h"
#include "elf.h"
#include "../lib/print.h"
#include "../lib/string.h"
#include "../lib/sync.h"
#include "../mm/pmm.h"
#include "../sched/timer.h"
#include "../drivers/keyboard.h"

// user_blobs.asm (generated): name table + embedded ELF files
extern "C" const uint8_t* const user_blob_start[];
extern "C" const uint8_t* const user_blob_end[];
extern "C" const char* const    user_blob_name[];
extern "C" const uint64_t       user_blob_count;

namespace {

Process  table[process::MAX];
int      next_pid = 1;
Process* fg;
process::Program progs[32];
int      prog_count = -1;

const char* describe(const char* n) {
    if (!strcmp(n, "hello"))  return "pozdrav, ukazka syscallu a cteni z klavesnice";
    if (!strcmp(n, "bounce")) return "animace ctverce pres FB_FILL (spust na pozadi: bg)";
    if (!strcmp(n, "primes")) return "CPU narocny vypocet prvocisel (test preempce)";
    if (!strcmp(n, "crash"))  return "zapise na NULL - kernel ho ukonci a prezije";
    if (!strcmp(n, "spawner"))return "spusti dalsi procesy pres SPAWN/WAIT";
    return "";
}

void load_programs() {
    if (prog_count >= 0) return;
    prog_count = 0;
    for (uint64_t i = 0; i < user_blob_count && prog_count < 32; i++)
        progs[prog_count++] = {user_blob_name[i], user_blob_start[i],
                               (uint64_t)(user_blob_end[i] - user_blob_start[i]), describe(user_blob_name[i])};
}

bool map_user_stack(vmm::AddressSpace* as) {
    for (uint64_t v = process::USER_STACK_TOP - process::USER_STACK_SIZE; v < process::USER_STACK_TOP; v += 4096) {
        uint64_t p = pmm::alloc_page();
        if (!p || !vmm::map(as, v, p, vmm::USER | vmm::WRITE | vmm::NX)) return false;
    }
    return true;
}

} // namespace

namespace process {

const Program* programs(int* count) { load_programs(); *count = prog_count; return progs; }

const Program* find_program(const char* name) {
    load_programs();
    for (int i = 0; i < prog_count; i++) if (!strcmp(progs[i].name, name)) return &progs[i];
    return nullptr;
}

Process* spawn(const char* name, bool detached, const char** error) {
    const Program* prog = find_program(name);
    if (!prog) { if (error) *error = "program nenalezen"; return nullptr; }

    Process* p = nullptr;
    {
        IrqGuard g;
        for (auto& s : table) if (!s.used) { p = &s; break; }
        if (!p) { if (error) *error = "tabulka procesu je plna"; return nullptr; }
        *p = Process{};
        p->used = true;
        p->pid = next_pid++;
    }
    size_t n = strlen(name); if (n > sizeof(p->name) - 1) n = sizeof(p->name) - 1;
    memcpy(p->name, name, n);
    p->detached = detached;
    p->parent = current() ? current()->pid : 0;
    p->start_tick = timer::ticks();

    p->as = vmm::create_user_space();
    uint64_t entry = 0;
    const char* err = nullptr;
    if (!p->as) err = "nedostatek pameti";
    else if (!elf::load(p->as, prog->data, prog->size, &entry, &err)) {}
    else if (!map_user_stack(p->as)) err = "nelze alokovat zasobnik";
    if (err) {
        if (p->as) vmm::destroy_user_space(p->as);
        IrqGuard g; p->used = false;
        if (error) *error = err;
        return nullptr;
    }

    p->thread = sched::create_user_thread(p, name, entry, USER_STACK_TOP - 16);
    return p;
}

int wait(Process* p) {
    {
        IrqGuard g;
        while (!p->exited) p->waiters.wait();
    }
    int code = p->exit_code;
    IrqGuard g;
    if (fg == p) fg = nullptr;
    if (p->reaped) p->used = false;    // otherwise the reaper frees it
    else p->detached = true;
    return code;
}

Process* current() {
    Thread* t = sched::current();
    return t ? t->proc : nullptr;
}

Process* find(int pid) {
    IrqGuard g;
    for (auto& p : table) if (p.used && p.pid == pid) return &p;
    return nullptr;
}

void request_kill(Process* p) {
    if (!p) return;
    p->kill_requested = true;
    keyboard::wake_readers();       // in case it is blocked on input
    if (p->thread && p->thread->state == ThreadState::Sleeping) p->thread->wake_tick = 0;
}

void set_foreground(Process* p) { fg = p; }
Process* foreground() { return fg; }

void exit_current(int code) {
    if (Process* p = current()) p->exit_code = code;
    sched::exit();
}

void on_thread_exit(Process* p) {
    p->exited = true;
    if (fg == p) fg = nullptr;
    p->waiters.wake_all();
}

void on_reap(Process* p) {
    vmm::destroy_user_space(p->as);
    p->as = nullptr;
    p->thread = nullptr;
    p->reaped = true;
    if (p->detached) p->used = false;
}

void for_each(void (*fn)(Process*, void*), void* ctx) {
    IrqGuard g;
    for (auto& p : table) if (p.used && !p.exited) fn(&p, ctx);
}

}
