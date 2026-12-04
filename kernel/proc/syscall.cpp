#include "syscall.h"
#include "process.h"
#include "../../common/syscalls.h"
#include "../arch/x86_64/cpu.h"
#include "../arch/x86_64/gdt.h"
#include "../drivers/console.h"
#include "../drivers/keyboard.h"
#include "../lib/print.h"
#include "../lib/sync.h"
#include "../sched/sched.h"
#include "../sched/timer.h"

extern "C" void syscall_entry();

namespace {

uint64_t calls;

bool user_ok(uint64_t ptr, uint64_t len, bool write) {
    Process* p = process::current();
    return p && vmm::is_user_range(p->as, ptr, len, write);
}

int64_t sys_write(uint64_t buf, uint64_t len) {
    if (len > 64 * 1024) return sys::E_INVAL;
    if (!user_ok(buf, len, false)) return sys::E_FAULT;
    char tmp[257];
    const char* s = (const char*)buf;
    for (uint64_t done = 0; done < len;) {
        uint64_t n = len - done > 256 ? 256 : len - done;
        for (uint64_t i = 0; i < n; i++) tmp[i] = s[done + i] ? s[done + i] : ' ';
        tmp[n] = 0;
        kprintf("%s", tmp);
        done += n;
    }
    return (int64_t)len;
}

int64_t sys_spawn(uint64_t name_ptr) {
    char name[24];
    for (int i = 0;; i++) {
        if (i == 23 || !user_ok(name_ptr + i, 1, false)) return sys::E_FAULT;
        name[i] = ((const char*)name_ptr)[i];
        if (!name[i]) break;
    }
    const char* err;
    Process* p = process::spawn(name, false, &err);
    return p ? p->pid : sys::E_NOENT;
}

int64_t sys_wait(uint64_t pid) {
    Process* p = process::find((int)pid);
    Process* me = process::current();
    if (!p || p->parent != me->pid) return sys::E_INVAL;
    return process::wait(p);
}

} // namespace

extern "C" void syscall_dispatch(SyscallFrame* f) {
    calls++;
    Process* me = process::current();
    int64_t r = sys::E_NOSYS;
    switch (f->rax) {
    case sys::EXIT:      process::exit_current((int)f->rdi);
    case sys::WRITE:     r = sys_write(f->rdi, f->rsi); break;
    case sys::READ_CHAR: r = keyboard::getchar_interruptible(&me->kill_requested); break;
    case sys::SLEEP_MS:  sched::sleep_ms(f->rdi > 3600000 ? 3600000 : f->rdi); r = 0; break;
    case sys::YIELD:     sched::yield(); r = 0; break;
    case sys::GETPID:    r = me->pid; break;
    case sys::UPTIME_MS: r = (int64_t)timer::uptime_ms(); break;
    case sys::FB_FILL: {
        uint64_t x = f->rdi, y = f->rsi, w = f->rdx, h = f->r10;
        if (x > 8192 || y > 8192 || w > 8192 || h > 8192) { r = sys::E_INVAL; break; }
        IrqGuard g;
        console::fill_rect((uint32_t)x, (uint32_t)y, (uint32_t)w, (uint32_t)h, (uint32_t)f->r8);
        r = 0; break;
    }
    case sys::FB_INFO:
        if (!user_ok(f->rdi, 8, true)) { r = sys::E_FAULT; break; }
        ((uint32_t*)f->rdi)[0] = console::width();
        ((uint32_t*)f->rdi)[1] = console::height();
        r = 0; break;
    case sys::SPAWN: r = sys_spawn(f->rdi); break;
    case sys::WAIT:  r = sys_wait(f->rdi); break;
    }
    if (me && me->kill_requested) process::exit_current(-130);   // Ctrl+C / kill
    f->rax = (uint64_t)r;
}

namespace syscall {

void init() {
    cpu::wrmsr(0xC0000080, cpu::rdmsr(0xC0000080) | 1);                       // EFER.SCE
    // STAR: sysret CS = 0x10+16|3 = 0x23, SS = 0x10+8|3 = 0x1B; syscall CS = 0x08, SS = 0x10
    cpu::wrmsr(0xC0000081, (0x10ULL << 48) | ((uint64_t)gdt::KERNEL_CODE << 32));
    cpu::wrmsr(0xC0000082, (uint64_t)syscall_entry);                          // LSTAR
    cpu::wrmsr(0xC0000084, 0x200 | 0x400 | 0x100);                            // SFMASK: IF, DF, TF
}

uint64_t count() { return calls; }

}
