#pragma once
#include <stdint.h>
#include "../sched/sched.h"
#include "../mm/vmm.h"

struct Process {
    bool              used;
    int               pid;
    char              name[24];
    vmm::AddressSpace* as;
    Thread*           thread;
    int               parent;
    int               exit_code;
    bool              exited;      // thread finished, exit_code valid
    bool              reaped;      // address space freed
    bool              detached;    // nobody will wait() - slot freed on reap
    bool              kill_requested;
    uint64_t          start_tick;
    WaitQueue         waiters;
};

namespace process {

constexpr int MAX = 64;
constexpr uint64_t USER_STACK_TOP  = 0x00007FFFFFFFF000ULL;
constexpr uint64_t USER_STACK_SIZE = 64 * 1024;

// Built-in programs (linked into the kernel image)
struct Program { const char* name; const uint8_t* data; uint64_t size; const char* desc; };
const Program* programs(int* count);
const Program* find_program(const char* name);

Process* spawn(const char* program, bool detached, const char** error);
int      wait(Process* p);              // blocks until exit, releases the slot
Process* current();
Process* find(int pid);               // includes exited-but-not-waited
void     request_kill(Process* p);
void     set_foreground(Process* p);
Process* foreground();

[[noreturn]] void exit_current(int code);
void on_thread_exit(Process* p);        // scheduler, interrupts off
void on_reap(Process* p);               // scheduler reaper, kernel CR3

void for_each(void (*fn)(Process*, void*), void* ctx);
}
