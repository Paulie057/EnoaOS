// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../sys/fs_policy.h"
#include "syscall.h"
#include "../../common/ewcl_console.h"
#include "../../common/ewcl_file.h"
#include "../../common/ewcl_vm.h"
#include "../lib/bkl.h"
#include "process.h"
#include "../../common/syscalls.h"
#include "../arch/x86_64/cpu.h"
#include "../arch/x86_64/gdt.h"
#include "../arch/x86_64/idt.h"
#include "../drivers/console.h"
#include "../drivers/keyboard.h"
#include "../lib/print.h"
#include "../lib/sync.h"
#include "../sched/sched.h"
#include "../sched/timer.h"
#include "../fs/vfs.h"
#include "../mm/pmm.h"
#include "../lib/string.h"
#include "../drivers/rtc.h"
#include "../sys/license.h"
#include "../net/network.h"
#include "../net/ping.h"
#include "../net/socket.h"
#include "../net/stream.h"

extern "C" void syscall_entry();
extern "C" void compat_syscall_reject();

namespace {

uint64_t calls;

bool user_ok(uint64_t ptr, uint64_t len, bool write) {
    Process* p = process::current();
    if(!p)return false;
    if(p->abi==ProcessAbi::Native32&&(ptr>=0xC0000000ULL||len>0xC0000000ULL-ptr))return false;
    return vmm::is_user_range(p->as,ptr,len,write);
}

int64_t sys_write_console(uint64_t buf, uint64_t len) {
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

// Copies a NUL-terminated user string; false if unmapped or too long.
bool copy_str(uint64_t ptr, char* out, int max) {
    for (int i = 0; i < max; i++) {
        if (!user_ok(ptr + i, 1, false)) return false;
        out[i] = ((const char*)ptr)[i];
        if (!out[i]) return true;
    }
    return false;
}

int64_t sys_spawn(uint64_t name_ptr, uint64_t args_ptr) {
    char name[vfs::PATH_MAX], args[process::ARGS_MAX + 1] = "";
    if (!copy_str(name_ptr, name, sizeof(name))) return sys::E_FAULT;
    if (args_ptr && !copy_str(args_ptr, args, sizeof(args))) return sys::E_FAULT;
    const char* err;
    Process* p = process::spawn(name, args, nullptr, false, &err);
    if(!p)kprintf("  spawn %s: %s\n",name,err?err:"unknown error");
    return p ? p->pid : sys::E_NOENT;
}

bool user_path(uint64_t ptr, char* out) {
    char raw[vfs::PATH_MAX];
    Process* me = process::current();
    return copy_str(ptr, raw, sizeof(raw)) && vfs::normalize(me ? me->cwd : "/", raw, out, vfs::PATH_MAX);
}

void fill_entry(sys::DirEntry* d, const char* name, uint64_t size, bool dir, uint64_t mtime) {
    memset(d, 0, sizeof(*d));
    size_t n = strlen(name); if (n > sizeof(d->name) - 1) n = sizeof(d->name) - 1;
    memcpy(d->name, name, n);
    d->size = size; d->is_dir = dir; d->mtime = mtime;
}

constexpr int FD_BASE = 3;   // 0 stdin, 1 stdout, 2 stderr

net::Socket* socket_of(Process* me, uint64_t fd) {
    uint64_t i = fd - sys::SOCKET_FD_BASE;
    return fd >= (uint64_t)sys::SOCKET_FD_BASE && i < (uint64_t)sys::MAX_SOCKETS ? me->sockets[i] : nullptr;
}

int64_t sys_write(Process* me, uint64_t fd, uint64_t buf, uint64_t len) {
    if (fd == 1 || fd == 2) return sys_write_console(buf, len);
    if (net::Socket* s = socket_of(me, fd)) {
        if (len > 1024 * 1024) len = 1024 * 1024;
        if (!user_ok(buf, len, false)) return sys::E_FAULT;
        return net::socket_write(s, (const void*)buf, len);
    }
    uint64_t i = fd - FD_BASE;
    if (fd < FD_BASE || i >= (uint64_t)process::MAX_FDS || !me->fds[i]) return sys::E_BADF;
    if (len > 1024 * 1024) len = 1024 * 1024;
    if (!user_ok(buf, len, false)) return sys::E_FAULT;
    return vfs::write(me->fds[i], (const void*)buf, len);
}

int64_t sys_path_op(uint64_t path_ptr, int (*op)(const char*)) {
    char path[vfs::PATH_MAX];
    if (!user_path(path_ptr, path)) return sys::E_FAULT;
    return op(path);
}

int64_t sys_open(Process* me, uint64_t path_ptr, uint64_t flags) {
    char path[vfs::PATH_MAX];
    if (!user_path(path_ptr, path)) return sys::E_FAULT;
    int slot = -1;
    for (int i = 0; i < process::MAX_FDS; i++) if (!me->fds[i]) { slot = i; break; }
    if (slot < 0) return sys::E_MFILE;
    int err = 0;
    vfs::File* f = vfs::open(path, (uint32_t)flags & 31, &err);
    if (!f) return err ? err : sys::E_NOENT;
    me->fds[slot] = f;
    return slot + FD_BASE;
}

int64_t sys_read(Process* me, uint64_t fd, uint64_t buf, uint64_t len) {
    if (net::Socket* s = socket_of(me, fd)) {
        if (len > 64 * 1024) len = 64 * 1024;
        if (!user_ok(buf, len, true)) return sys::E_FAULT;
        return net::socket_read(s, (void*)buf, len, &me->kill_requested);
    }
    uint64_t i = fd - FD_BASE;
    if (fd < FD_BASE || i >= (uint64_t)process::MAX_FDS || !me->fds[i]) return sys::E_BADF;
    if (len > 1024 * 1024) len = 1024 * 1024;
    if (!user_ok(buf, len, true)) return sys::E_FAULT;
    return vfs::read(me->fds[i], (void*)buf, len);
}

int64_t sys_seek(Process* me, uint64_t fd, int64_t offset, uint64_t whence) {
    uint64_t i = fd - FD_BASE;
    if (fd < FD_BASE || i >= (uint64_t)process::MAX_FDS || !me->fds[i]) return sys::E_BADF;
    vfs::File* f = me->fds[i];
    int64_t base = whence == sys::SEEK_SET ? 0 : whence == sys::SEEK_CUR ? (int64_t)f->pos
                 : whence == sys::SEEK_END ? (int64_t)f->node.size : -1;
    if (base < 0) return sys::E_INVAL;
    int64_t to = base + offset;
    if (to < 0 || to > (int64_t)f->node.size) return sys::E_INVAL;   // no holes past the end
    f->pos = (uint64_t)to;
    return to;
}

int64_t sys_close(Process* me, uint64_t fd) {
    if (net::Socket* s = socket_of(me, fd)) {
        net::socket_close(s);
        me->sockets[fd - sys::SOCKET_FD_BASE] = nullptr;
        return 0;
    }
    uint64_t i = fd - FD_BASE;
    if (fd < FD_BASE || i >= (uint64_t)process::MAX_FDS || !me->fds[i]) return sys::E_BADF;
    vfs::close(me->fds[i]);
    me->fds[i] = nullptr;
    return 0;
}

int64_t sys_stat(uint64_t path_ptr, uint64_t out) {
    char path[vfs::PATH_MAX];
    if (!user_path(path_ptr, path)) return sys::E_FAULT;
    if (!user_ok(out, sizeof(sys::DirEntry), true)) return sys::E_FAULT;
    vfs::Inode n;
    if (!vfs::lookup(path, n)) return sys::E_NOENT;
    const char* base = path;
    for (const char* c = path; *c; c++) if (*c == '/' && c[1]) base = c + 1;
    fill_entry((sys::DirEntry*)out, base, n.size, n.dir, n.mtime);
    return 0;
}

int64_t sys_readdir(uint64_t path_ptr, uint64_t index, uint64_t out) {
    char path[vfs::PATH_MAX];
    if (!user_path(path_ptr, path)) return sys::E_FAULT;
    if (!user_ok(out, sizeof(sys::DirEntry), true)) return sys::E_FAULT;
    struct Ctx { uint64_t want, i; vfs::DirEntry e; bool found; } c{index, 0, {}, false};
    if (!vfs::list(path, [](const vfs::DirEntry& e, void* p) {
            auto* c = (Ctx*)p;
            if (c->i++ == c->want) { c->e = e; c->found = true; return false; }
            return true;
        }, &c)) return sys::E_NOENT;
    if (!c.found) return 0;
    fill_entry((sys::DirEntry*)out, c.e.name, c.e.size, c.e.dir, c.e.mtime);
    return 1;
}

int64_t sys_net_connect(Process* me, uint64_t host_ptr, uint64_t port, uint64_t flags, uint64_t timeout) {
    char host[128];
    if (!copy_str(host_ptr, host, sizeof(host))) return sys::E_FAULT;
    if (!host[0] || !port || port > 65535 || (flags & ~(uint64_t)sys::NET_TLS)) return sys::E_INVAL;
    int slot = -1;
    for (int i = 0; i < sys::MAX_SOCKETS; i++) if (!me->sockets[i]) { slot = i; break; }
    if (slot < 0) return sys::E_MFILE;
    net::Socket* s = nullptr;
    long r = net::socket_connect(host, (uint16_t)port, flags & sys::NET_TLS, (uint32_t)timeout, &s);
    if (r) return r;
    me->sockets[slot] = s;
    return sys::SOCKET_FD_BASE + slot;
}

int64_t sys_net_resolve(uint64_t host_ptr, uint64_t out) {
    char host[128];
    if (!copy_str(host_ptr, host, sizeof(host))) return sys::E_FAULT;
    if (!user_ok(out, 4, true)) return sys::E_FAULT;
    uint8_t ip[4]; const char* why; net::Err code = net::OK;
    if (!net::resolve(host, ip, 8000, &why, &code)) return net::error_code(code);
    memcpy((void*)out, ip, 4);
    return 0;
}

int64_t sys_net_ping(uint64_t ip_ptr, uint64_t seq, uint64_t timeout) {
    if (!user_ok(ip_ptr, 4, false)) return sys::E_FAULT;
    uint8_t ip[4]; memcpy(ip, (const void*)ip_ptr, 4);
    if (!timeout || timeout > 10000) timeout = 2000;
    int64_t us = net::ping(ip, (uint16_t)seq, (uint32_t)timeout);
    return us >= 0 ? us : us == -2 ? sys::E_NETDOWN : sys::E_TIMEDOUT;
}

int64_t sys_net_info(uint64_t out) {
    if (!user_ok(out, sizeof(sys::NetInfo), true)) return sys::E_FAULT;
    network::Info i; network::info(i);
    auto* o = (sys::NetInfo*)out;
    memset(o, 0, sizeof(*o));
    o->up = i.up;
    memcpy(o->ip, i.ip, 4); memcpy(o->mask, i.mask, 4); memcpy(o->gateway, i.gateway, 4); memcpy(o->dns, i.dns, 4);
    memcpy(o->mac, i.mac, 6);
    size_t n = strlen(i.nic); if (n > sizeof(o->nic) - 1) n = sizeof(o->nic) - 1;
    memcpy(o->nic, i.nic, n);
    return 0;
}

int64_t sys_wait(uint64_t pid) {
    Process* p = process::find((int)pid);
    Process* me = process::current();
    if (!p || p->parent != me->pid) return sys::E_INVAL;
    return process::wait(p);
}

} // namespace

static void dispatch_locked(SyscallFrame* f);

// File system calls run without the big kernel lock: the VFS, file systems,
// block drivers, heap and clock have their own locks. Console output, the
// keyboard, sockets, processes and devices still need it.
static bool file_call(const SyscallFrame* f) {
    switch (f->rax) {
    case sys::OPEN: case sys::STAT: case sys::READDIR: case sys::MKDIR: case sys::UNLINK:
        return true;
    case sys::READ: case sys::WRITE: case sys::CLOSE: case sys::SEEK:
        return f->rdi >= (uint64_t)FD_BASE && f->rdi < (uint64_t)sys::SOCKET_FD_BASE;
    default:
        return false;
    }
}

// Cheap calls touch only the scheduler (own spinlock) or the calling thread:
// they run on every CPU at once. Everything else takes the big kernel lock.
extern "C" void syscall_dispatch(SyscallFrame* f) {
    __atomic_add_fetch(&calls, 1, __ATOMIC_RELAXED);
    Process* me = process::current();
    // Native32 processes must use the dedicated ABI even if they far-jump
    // to the 64-bit user selector.
    if(me&&me->abi==ProcessAbi::Native32){bkl::enter();process::exit_current(-38);}
    int64_t r;
    switch (f->rax) {
    case sys::SLEEP_MS:  sched::sleep_ms(f->rdi > 3600000 ? 3600000 : f->rdi); r = 0; break;
    case sys::YIELD:     sched::yield(); r = 0; break;
    case sys::GETPID:    r = me->pid; break;
    case sys::UPTIME_MS: r = (int64_t)timer::uptime_ms(); break;
    default:
        if (file_call(f)) {
            dispatch_locked(f);                   // name kept: the body is shared with locked calls
            if (me && me->kill_requested) { bkl::enter(); process::exit_current(-130); }
            return;
        }
        bkl::enter();
        dispatch_locked(f);
        bkl::leave();
        return;
    }
    if (me && me->kill_requested) { bkl::enter(); process::exit_current(-130); }
    f->rax = (uint64_t)r;
}

static void dispatch_locked(SyscallFrame* f) {
    Process* me = process::current();
    int64_t r = sys::E_NOSYS;
    switch (f->rax) {
    case sys::EXIT:      process::exit_current((int)f->rdi);
    case sys::WRITE:     r = sys_write(me, f->rdi, f->rsi, f->rdx); break;
    case sys::READ_CHAR:
        if ((f->rdi & 1) && !keyboard::has_key()) { r = sys::E_AGAIN; break; }
        r = keyboard::getchar_interruptible(&me->kill_requested); break;
    case sys::BRK: r = (int64_t)process::brk(me, f->rdi); break;
    case sys::TTY_SIZE: r = (int64_t)((uint64_t)console::cols() << 16 | (console::rows() > 1 ? console::rows() - 1 : 1)); break;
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
    case sys::SPAWN:   r = sys_spawn(f->rdi, f->rsi); break;
    case sys::WAIT:    r = sys_wait(f->rdi); break;
    case sys::OPEN:    r = sys_open(me, f->rdi, f->rsi); break;
    case sys::READ:    r = sys_read(me, f->rdi, f->rsi, f->rdx); break;
    case sys::SEEK:    r = sys_seek(me, f->rdi, (int64_t)f->rsi, f->rdx); break;
    case sys::CLOSE:   r = sys_close(me, f->rdi); break;
    case sys::STAT:    r = sys_stat(f->rdi, f->rsi); break;
    case sys::READDIR: r = sys_readdir(f->rdi, f->rsi, f->rdx); break;
    case sys::MKDIR:   r = sys_path_op(f->rdi, vfs::mkdir); break;
    case sys::UNLINK:  r = sys_path_op(f->rdi, vfs::unlink); break;
    case sys::TIME:    r = (int64_t)rtc::unix_time(); break;
    case sys::NET_INFO:    r = sys_net_info(f->rdi); break;
    case sys::NET_RESOLVE: r = sys_net_resolve(f->rdi, f->rsi); break;
    case sys::NET_PING:    r = sys_net_ping(f->rdi, f->rsi, f->rdx); break;
    case sys::GETCWD: {
        size_t n = strlen(me->cwd);
        if (f->rsi < n + 1) { r = sys::E_INVAL; break; }
        if (!user_ok(f->rdi, n + 1, true)) { r = sys::E_FAULT; break; }
        memcpy((void*)f->rdi, me->cwd, n + 1);
        r = (int64_t)n;
        break;
    }
    case sys::CHDIR: {
        char raw[vfs::PATH_MAX], path[vfs::PATH_MAX];
        if (!copy_str(f->rdi, raw, sizeof(raw)) || !vfs::normalize(me->cwd, raw, path, sizeof(path))) { r = sys::E_INVAL; break; }
        vfs::Inode node;
        if (!vfs::lookup(path, node)) { r = sys::E_NOENT; break; }
        if (!node.dir) { r = sys::E_INVAL; break; }
        if (strlen(path) >= sizeof(me->cwd)) { r = sys::E_INVAL; break; }
        memcpy(me->cwd, path, strlen(path) + 1);
        r = 0;
        break;
    }
    case sys::PROJECT_DOMAIN: {                    // the only way programs change /etc/studio.domains
        char name[128];
        if (!copy_str(f->rdi, name, sizeof(name))) { r = sys::E_FAULT; break; }
        r = f->rsi == 0 ? fs_policy::domain_add(name) : f->rsi == 1 ? fs_policy::domain_remove(name) : sys::E_INVAL;
        break;
    }
    case sys::NET_LISTEN:
    case sys::NET_ACCEPT: {
        int i = 0;
        while (i < sys::MAX_SOCKETS && me->sockets[i]) ++i;
        if (i == sys::MAX_SOCKETS) { r = sys::E_MFILE; break; }
        if (f->rax == sys::NET_LISTEN) {
            if (!f->rdi || f->rdi > 65535) { r = sys::E_INVAL; break; }
            r = net::socket_listen(f->rdi, &me->sockets[i]);
        } else r = net::socket_accept(socket_of(me, f->rdi), &me->sockets[i], &me->kill_requested);
        if (!r) r = sys::SOCKET_FD_BASE+i;
        break;
    }
    case sys::NET_CONNECT: r = sys_net_connect(me, f->rdi, f->rsi, f->rdx, f->r10); break;
    case sys::LICENSE_INFO: {
        if (!user_ok(f->rdi, sizeof(sys::LicenseInfo), true)) { r = sys::E_FAULT; break; }
        auto* o = (sys::LicenseInfo*)f->rdi;
        const license::Info& li = license::current();
        memset(o, 0, sizeof(*o));
        o->edition = li.edition;
        o->seats = li.valid ? li.seats : 1;
        o->expires = li.expires;
        memcpy(o->licensee, li.licensee, sizeof(o->licensee) - 1);
        const char* en = license::edition_name(li.edition);
        memcpy(o->edition_name, en, strlen(en));
        o->valid = li.valid;
        o->dev_key = license::dev_key();
        r = 0; break;
    }
    }
    if (me && me->kill_requested) process::exit_current(-130);   // Ctrl+C / kill
    f->rax = (uint64_t)r;
}

// INT 0x80 uses EAX=number, EBX/ECX/EDX=arguments, EAX=result.
// A deliberately small native ABI, not Linux i386 syscall numbers.
// The interrupt dispatcher already holds the big kernel lock.
// The PE32 bridge uses stdcall stack arguments. It deliberately exposes no
// native file descriptors, arbitrary kernel objects or Windows kernel calls.
static void ewcl_dispatch(Process* p,InterruptFrame* f){
    uint32_t call=uint32_t(f->rax);
    unsigned n=ewcl::argc(call);
    if(n>7){p->ewcl_error=120;f->rax=0;return;}
    uint32_t a[7]{};
    uint64_t sp=uint32_t(f->rsp);
    if(n&&!user_ok(sp+4,n*4,false)){
        p->ewcl_error=998;
        f->rax=(call==ewcl::CreateFileA||call==ewcl::CreateFileW||call==ewcl::GetFileSize||call==ewcl::SetFilePointer)?ewcl_file::INVALID:0;
        return;
    }
    if(n)memcpy(a,(const void*)(uintptr_t)(sp+4),n*4);
    uint32_t result=0;
    auto file_slot=[&](uint32_t h){
        int i=p->ewcl_handles.find(h);
        return i>=0&&i<process::MAX_FDS&&p->fds[i]?i:-1;
    };
    auto store=[&](uint32_t ptr,uint32_t value){memcpy((void*)(uintptr_t)ptr,&value,4);};
    switch(call){
    case ewcl::ExitProcess:process::exit_current(int32_t(a[0]));
    case ewcl::GetStdHandle:
        if(a[0]==uint32_t(-11))result=1;
        else if(a[0]==uint32_t(-12))result=2;
        else if(a[0]==uint32_t(-10))result=0; // no input stream yet
        else{p->ewcl_error=87;result=0xffffffffu;}
        break;
    case ewcl::CreateFileA:case ewcl::CreateFileW:{
        result=ewcl_file::INVALID;
        ewcl_file::OpenPlan plan;
        if(a[2]||a[3]||(a[5]&&a[5]!=0x80)||a[6]||!ewcl_file::plan(a[1],a[4],plan)){
            p->ewcl_error=87;break;
        }
        char raw[vfs::PATH_MAX],path[vfs::PATH_MAX];
        unsigned word=call==ewcl::CreateFileW?2:1;
        bool fault=false;
        if(!ewcl_file::path([&](unsigned i,uint32_t& c){
            uint64_t addr=uint64_t(a[0])+i*word;
            if(!a[0]||!user_ok(addr,word,false)){fault=true;return false;}
            c=0;memcpy(&c,(const void*)(uintptr_t)addr,word);return true;
        },raw,sizeof raw)||!vfs::normalize(p->cwd,raw,path,sizeof path)){
            p->ewcl_error=fault?998:123;break;
        }
        int slot=-1;
        for(int i=0;i<process::MAX_FDS;i++)if(!p->fds[i]){slot=i;break;}
        if(slot<0||p->ewcl_handles.next==ewcl_file::INVALID){p->ewcl_error=4;break;}
        vfs::Inode node;bool exists=vfs::lookup(path,node);
        bool duplicate=false;
        if(exists)for(auto* file:p->fds)
            if(file&&file->node.fs==node.fs&&file->node.loc==node.loc)duplicate=true;
        if(duplicate){p->ewcl_error=32;break;}
        int error=0;auto* file=vfs::open(path,plan.flags,&error);
        if(!file){p->ewcl_error=ewcl_file::error(error);break;}
        result=p->ewcl_handles.assign(unsigned(slot));
        if(result==ewcl_file::INVALID){vfs::close(file);p->ewcl_error=4;break;}
        p->fds[slot]=file;
        if(plan.check_exists)p->ewcl_error=exists?183:0;
        break;
    }
    case ewcl::WriteFile:case ewcl::ReadFile:{
        bool write=call==ewcl::WriteFile;
        if(a[3]&&!user_ok(a[3],4,true)){p->ewcl_error=998;break;}
        if(a[3])store(a[3],0);
        bool console=write&&(a[0]==1||a[0]==2);
        int slot=file_slot(a[0]);
        if(!console&&slot<0){p->ewcl_error=6;break;}
        if(!a[3]||a[4]||a[2]>65536){p->ewcl_error=87;break;}
        if(!console&&!(p->fds[slot]->flags&(write?vfs::O_WRITE:vfs::O_READ))){p->ewcl_error=5;break;}
        if(a[2]&&!user_ok(a[1],a[2],!write)){p->ewcl_error=998;break;}
        int64_t done=0;
        if(a[2]){
            if(console)done=sys_write_console(a[1],a[2]);
            else if(write)done=vfs::write(p->fds[slot],(const void*)(uintptr_t)a[1],a[2]);
            else done=vfs::read(p->fds[slot],(void*)(uintptr_t)a[1],a[2]);
        }
        if(done<0){p->ewcl_error=ewcl_file::error(done);break;}
        store(a[3],uint32_t(done));result=1;break;
    }
    case ewcl::CloseHandle:{
        int slot=file_slot(a[0]);
        if(slot<0){p->ewcl_error=6;break;}
        vfs::close(p->fds[slot]);p->fds[slot]=nullptr;
        p->ewcl_handles.close(unsigned(slot));result=1;break;
    }
    case ewcl::GetFileSize:{
        result=ewcl_file::INVALID;int slot=file_slot(a[0]);
        if(slot<0){p->ewcl_error=6;break;}
        if(a[1]&&!user_ok(a[1],4,true)){p->ewcl_error=998;break;}
        uint64_t size=p->fds[slot]->node.size;
        if(a[1])store(a[1],uint32_t(size>>32));
        result=uint32_t(size);p->ewcl_error=0;break;
    }
    case ewcl::SetFilePointer:{
        result=ewcl_file::INVALID;int slot=file_slot(a[0]);
        if(slot<0){p->ewcl_error=6;break;}
        if(a[2]||a[3]>2){p->ewcl_error=87;break;}
        auto* file=p->fds[slot];
        uint64_t base=a[3]==0?0:a[3]==1?file->pos:file->node.size;
        if(base>0xffffffffu){p->ewcl_error=87;break;}
        int64_t to=int64_t(base)+int32_t(a[1]);
        if(to<0){p->ewcl_error=131;break;}
        if(uint64_t(to)>file->node.size||uint64_t(to)>0xffffffffu){p->ewcl_error=87;break;}
        file->pos=uint64_t(to);result=uint32_t(to);p->ewcl_error=0;break;
    }
    case ewcl::GetFileType:
        if(a[0]==1||a[0]==2)result=2;
        else if(file_slot(a[0])>=0)result=1;
        else p->ewcl_error=6;
        break;
    case ewcl::VirtualAlloc:{
        if(a[0]||a[2]!=ewcl_vm::COMMIT_RESERVE||!a[1]||a[1]>ewcl_vm::MAX_BLOCK||
           (a[3]!=ewcl_vm::READONLY&&a[3]!=ewcl_vm::READWRITE)){
            p->ewcl_error=87;break;
        }
        result=p->ewcl_regions.allocate(a[1],a[3],[&](uint32_t va){return !vmm::translate(p->as,va);},
            [&](uint32_t va,uint32_t protect){
                uint64_t phys=pmm::alloc_page();
                if(!phys)return false;
                memset(pmm::phys_to_virt(phys),0,4096);
                if(!vmm::map(p->as,va,phys,vmm::USER|vmm::NX|(protect==ewcl_vm::READWRITE?vmm::WRITE:0))){
                    pmm::free_page(phys);return false;
                }
                return true;
            },[&](uint32_t va){if(auto phys=vmm::unmap(p->as,va))pmm::free_page(phys);});
        if(!result)p->ewcl_error=8;
        break;
    }
    case ewcl::VirtualFree:
        if(a[1]||a[2]!=ewcl_vm::RELEASE){p->ewcl_error=87;break;}
        result=p->ewcl_regions.release(a[0],[&](uint32_t va){
            if(auto phys=vmm::unmap(p->as,va))pmm::free_page(phys);
        })?1:0;
        if(!result)p->ewcl_error=487;
        break;
    case ewcl::GetLastError:result=p->ewcl_error;break;
    case ewcl::SetLastError:p->ewcl_error=a[0];break;
    case ewcl::GetCurrentProcessId:result=uint32_t(p->pid);break;
    case ewcl::Sleep:if(!a[0])sched::yield();else sched::sleep_ms(a[0]>60000?60000:a[0]);break;
    }
    if(p->kill_requested)process::exit_current(-130);
    f->rax=result;
}
static void compat_dispatch(InterruptFrame* f){
    Process* p=process::current();
    if(f->cs!=gdt::USER_CODE32||!p||p->abi!=ProcessAbi::Native32){
        f->rax=uint64_t(sys::E_NOSYS);return;
    }
    __atomic_add_fetch(&calls,1,__ATOMIC_RELAXED);
    if(p->ewcl_console){ewcl_dispatch(p,f);return;}
    uint32_t a=uint32_t(f->rbx),b=uint32_t(f->rcx),c=uint32_t(f->rdx);
    int64_t result=sys::E_NOSYS;
    switch(uint32_t(f->rax)){
    case sys::EXIT:process::exit_current(int32_t(a));
    case sys::WRITE:
        result=(a==1||a==2)?sys_write_console(b,c):
            (a>=FD_BASE&&a<FD_BASE+process::MAX_FDS)?sys_write(p,a,b,c):sys::E_BADF;break;
    case sys::OPEN:
        result=(b&~31u)?sys::E_INVAL:sys_open(p,a,b);break;
    case sys::READ:
        result=(a>=FD_BASE&&a<FD_BASE+process::MAX_FDS)?sys_read(p,a,b,c):sys::E_BADF;break;
    case sys::CLOSE:
        result=(a>=FD_BASE&&a<FD_BASE+process::MAX_FDS)?sys_close(p,a):sys::E_BADF;break;
    case sys::GETCWD:{
        unsigned n=strlen(p->cwd);
        if(b<n+1)result=sys::E_INVAL;
        else if(!user_ok(a,n+1,true))result=sys::E_FAULT;
        else{memcpy((void*)(uintptr_t)a,p->cwd,n+1);result=n;}
        break;
    }
    case sys::GETPID:result=p->pid;break;
    case sys::YIELD:sched::yield();result=0;break;
    case sys::SLEEP_MS:sched::sleep_ms(a>60000?60000:a);result=0;break;
    case sys::BRK:result=process::brk(p,a);break;
    }
    if(p->kill_requested)process::exit_current(-130);
    f->rax=uint32_t(result);
}
extern "C" [[noreturn]] void compat_bad_syscall(){
    bkl::enter();process::exit_current(-38);
}

namespace syscall {

void init() {
    idt::set_handler(0x80,compat_dispatch);
    uint32_t a,b,c,d;
    cpu::cpuid(0,a,b,c,d);
    // AMD/Hygon define CSTAR for compatibility-mode SYSCALL. Intel raises #UD.
    if((b==0x68747541&&d==0x69746e65&&c==0x444d4163)||
       (b==0x6f677948&&d==0x6e65476e&&c==0x656e6975))
        cpu::wrmsr(0xC0000083,(uint64_t)compat_syscall_reject);
    cpu::cpuid(1,a,b,c,d);
    if(d&(1u<<11))cpu::wrmsr(0x174,0); // disable SYSENTER; no legacy entry stack

    cpu::wrmsr(0xC0000080, cpu::rdmsr(0xC0000080) | 1);                       // EFER.SCE
    // STAR: sysret CS = 0x10+16|3 = 0x23, SS = 0x10+8|3 = 0x1B; syscall CS = 0x08, SS = 0x10
    cpu::wrmsr(0xC0000081, (0x10ULL << 48) | ((uint64_t)gdt::KERNEL_CODE << 32));
    cpu::wrmsr(0xC0000082, (uint64_t)syscall_entry);                          // LSTAR
    cpu::wrmsr(0xC0000084, 0x200 | 0x400 | 0x100);                            // SFMASK: IF, DF, TF
}

uint64_t count() { return calls; }

}
