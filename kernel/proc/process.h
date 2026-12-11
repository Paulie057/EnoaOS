// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>
#include "../sched/sched.h"
#include "../mm/vmm.h"
#include "../fs/vfs.h"
#include "../../common/ewcl_file.h"
#include "../../common/ewcl_vm.h"

namespace net { struct Socket; }

enum class ProcessAbi : uint8_t { Native64, Native32 };

struct Process {
    bool              used;
    ProcessAbi        abi=ProcessAbi::Native64;
    bool              ewcl_console=false;
    uint32_t          ewcl_error=0;
    ewcl_file::Handles ewcl_handles{};
    ewcl_vm::Regions ewcl_regions{};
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
    vfs::File*        fds[16];
    net::Socket*      sockets[8];  // fds 32..39 (sys::SOCKET_FD_BASE)
    char              path[vfs::PATH_MAX];
    char              cwd[vfs::PATH_MAX];
    uint64_t          heap_start, heap_end;   // brk area right after the program image
};

namespace process {

constexpr int MAX = 64;
constexpr uint64_t USER_STACK_TOP  = 0x00007FFFFFFFF000ULL;
constexpr uint64_t USER_STACK_TOP32 = 0xBFFFF000ULL;
constexpr uint64_t stack_top(ProcessAbi abi){return abi==ProcessAbi::Native32?USER_STACK_TOP32:USER_STACK_TOP;}
constexpr uint64_t USER_STACK_SIZE = 1024 * 1024;     // interpreters recurse deeply
constexpr uint64_t HEAP_MAX        = 1ULL << 30;       // per process

// brk(): grows or shrinks the heap; returns the current end (0 = query)
uint64_t brk(Process* p, uint64_t new_end);

constexpr int MAX_FDS = 16;
constexpr int ARGS_MAX = 200;

// Resolve a native executable: explicit path, /bin, Program Files, legacy /apps.
bool resolve_program(const char* program,const char* cwd,char* path,unsigned capacity,bool allow32=false);
// program: absolute path, relative path containing '/', or bare executable name
// cwd: working directory for relative paths (nullptr = inherit from the caller, or "/")
Process* spawn(const char* program, const char* args, const char* cwd, bool detached, const char** error,bool allow32=false,bool win32=false);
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
