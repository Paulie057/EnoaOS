// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "process.h"
#include "../../common/app_layout.h"
#include "../../common/elf_image.h"
#include "../net/socket.h"
#include "elf.h"
#include "ewcl.h"
#include "../lib/print.h"
#include "../lib/string.h"
#include "../lib/sync.h"
#include "../mm/pmm.h"
#include "../sched/timer.h"
#include "../drivers/keyboard.h"
#include "../mm/heap.h"

static const char* strchr_(const char* s, char c) { for (; *s; s++) if (*s == c) return s; return nullptr; }

namespace {

Process  table[process::MAX];
int      next_pid = 1;
Process* fg;

bool map_user_stack(vmm::AddressSpace* as,uint64_t top) {
    for (uint64_t v = top - process::USER_STACK_SIZE; v < top; v += 4096) {
        uint64_t p = pmm::alloc_page();
        if (!p) return false;
        if(!vmm::map(as,v,p,vmm::USER|vmm::WRITE|vmm::NX)){pmm::free_page(p);return false;}
    }
    return true;
}

} // namespace

namespace process {

// Collect directory names before lookup: VFS list callbacks must not reenter VFS.
static bool search_packages(const char* root,const char* program,char* path,unsigned cap){
    struct Dirs {char name[64][32];unsigned count;};
    auto* dirs=new Dirs{};
    if(!dirs)return false;
    vfs::list(root,[](const vfs::DirEntry& e,void* context){
        auto* d=static_cast<Dirs*>(context);
        unsigned len=strlen(e.name);
        if(!e.dir||!len||len>=32||!strcmp(e.name,".")||!strcmp(e.name,".."))return true;
        if(d->count>=64)return false;
        memcpy(d->name[d->count++],e.name,len+1);return true;
    },dirs);
    // Stable ordering, independent of FAT directory insertion order.
    for(unsigned i=1;i<dirs->count;i++)for(unsigned j=i;j>0&&strcmp(dirs->name[j-1],dirs->name[j])>0;j--){
        char tmp[32];memcpy(tmp,dirs->name[j-1],32);
        memcpy(dirs->name[j-1],dirs->name[j],32);memcpy(dirs->name[j],tmp,32);
    }
    bool found=false;vfs::Inode node;
    for(unsigned i=0;i<dirs->count&&!found;i++){
        unsigned len=strlen(root)+strlen(dirs->name[i])+strlen(program)+3;
        if(len>cap)continue;
        ksnprintf(path,cap,"%s/%s/%s",root,dirs->name[i],program);
        found=vfs::lookup(path,node)&&!node.dir;
    }
    delete dirs;return found;
}
bool resolve_program(const char* program,const char* cwd,char* path,unsigned capacity,bool allow32){
    if(!program||!*program||!path||!capacity)return false;
    if(!cwd)cwd=current()?current()->cwd:"/";
    vfs::Inode node;
    if(strchr_(program,'/'))return vfs::normalize(cwd,program,path,capacity)&&vfs::lookup(path,node)&&!node.dir;
    if(!strcmp(program,".")||!strcmp(program,"..")||strchr_(program,'\\')||strlen(program)+6>capacity)return false;
    ksnprintf(path,capacity,"/bin/%s",program);
    if(vfs::lookup(path,node)&&!node.dir)return true;
    return (allow32&&search_packages(app_layout::X86,program,path,capacity))||
           search_packages(app_layout::NATIVE,program,path,capacity)||
           search_packages(app_layout::LEGACY,program,path,capacity);
}

Process* spawn(const char* program, const char* args, const char* cwd, bool detached, const char** error,bool allow32,bool win32) {
    if (!cwd) cwd = current() ? current()->cwd : "/";
    char path[vfs::PATH_MAX]{};
    uint8_t* image; uint64_t image_size;
    if(win32){
        vfs::Inode node;
        if(detached||allow32||!vfs::normalize(cwd,program,path,sizeof path)||
           !vfs::lookup(path,node)||node.dir||node.size>16*1024*1024){
            if(error)*error="EWCL: neplatny soubor nebo rezim";return nullptr;
        }
    }else if(!resolve_program(program,cwd,path,sizeof(path),allow32)){
        if(error)*error="program nenalezen";return nullptr;
    }
    if(!vfs::read_all(path,&image,&image_size)){if(error)*error="program nelze cist";return nullptr;}
    elf_image::Image format;
    if(!win32){
        if(!elf_image::validate(image,image_size,format,error)){kfree(image);return nullptr;}
        if(format.abi==elf_image::Abi::I386&&!allow32){if(error)*error="ELF32: pouzij experimentalni run32";kfree(image);return nullptr;}
        if(allow32&&format.abi!=elf_image::Abi::I386){if(error)*error="run32 vyzaduje ELF32";kfree(image);return nullptr;}
    }
    const char* name = path;
    for (const char* c = path; *c; c++) if (*c == '/') name = c + 1;

    Process* p = nullptr;
    {
        IrqGuard g;
        for (auto& s : table) if (!s.used) { p = &s; break; }
        if (!p) { if (error) *error = "tabulka procesu je plna"; kfree(image); return nullptr; }
        *p = Process{};
        p->used = true;
        p->abi=win32||format.abi==elf_image::Abi::I386?ProcessAbi::Native32:ProcessAbi::Native64;
        p->ewcl_console=win32;
        p->pid = next_pid++;
    }
    size_t n = strlen(name); if (n > sizeof(p->name) - 1) n = sizeof(p->name) - 1;
    memcpy(p->name, name, n);
    memcpy(p->path, path, sizeof(p->path));
    { size_t c = strlen(cwd); if (c > sizeof(p->cwd) - 1) c = sizeof(p->cwd) - 1; memcpy(p->cwd, cwd, c); p->cwd[c] = 0; }
    p->detached = detached;
    p->parent = current() ? current()->pid : 0;
    p->start_tick = timer::ticks();

    p->as = vmm::create_user_space();
    uint64_t entry = 0;
    const char* err = nullptr;
    if (!p->as) err = "nedostatek pameti";
    else if (!(win32?ewcl::load(p->as,image,image_size,entry,p->heap_start,&err):
             elf::load(p->as,image,image_size,&entry,&err,&p->heap_start,allow32))) {}
    else if(p->heap_start>=stack_top(p->abi)-USER_STACK_SIZE)err="ELF koliduje se zasobnikem";
    else if (!map_user_stack(p->as,stack_top(p->abi))) err = "nelze alokovat zasobnik";
    p->heap_end = p->heap_start;
    kfree(image);
    if (err) {
        if (p->as) vmm::destroy_user_space(p->as);
        IrqGuard g; p->used = false;
        if (error) *error = err;
        return nullptr;
    }

    // argument string at the very top of the user stack; crt0 gets its address in rdi
    uint64_t args_va = stack_top(p->abi) - 256;
    {
        auto* dst = (char*)pmm::phys_to_virt(vmm::translate(p->as, args_va));
        size_t n = args ? strlen(args) : 0;
        if (n > ARGS_MAX) n = ARGS_MAX;
        if (n) memcpy(dst, args, n);
        dst[n] = 0;
    }
    uint64_t sp=stack_top(p->abi)-512;
    if(win32){
        sp-=4;
        ewcl::put32((uint8_t*)pmm::phys_to_virt(vmm::translate(p->as,sp)),uint32_t(ewcl::STUB_BASE+ewcl::RETURN_SLOT));
    }
    p->thread = sched::create_user_thread(p,name,entry,sp,win32?0:args_va);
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
    for (auto& f : p->fds) if (f) { vfs::close(f); f = nullptr; }
    for (auto& s : p->sockets) if (s) { net::socket_close(s); s = nullptr; }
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


uint64_t brk(Process* p, uint64_t want) {
    if (!want) return p->heap_end;
    if (want < p->heap_start || want > p->heap_start + HEAP_MAX || want >= stack_top(p->abi) - USER_STACK_SIZE) return p->heap_end;
    uint64_t old_top = (p->heap_end + 0xFFF) & ~0xFFFULL, new_top = (want + 0xFFF) & ~0xFFFULL;
    for (uint64_t v = old_top; v < new_top; v += 4096) {          // grow: zeroed pages
        uint64_t phys = pmm::alloc_page();
        if (!phys || !vmm::map(p->as, v, phys, vmm::USER | vmm::WRITE | vmm::NX)) {
            if (phys) pmm::free_page(phys);
            for (uint64_t u = old_top; u < v; u += 4096) if (uint64_t ph = vmm::unmap(p->as, u)) pmm::free_page(ph);
            return p->heap_end;                                    // out of memory: unchanged
        }
    }
    for (uint64_t v = new_top; v < old_top; v += 4096)             // shrink
        if (uint64_t ph = vmm::unmap(p->as, v)) pmm::free_page(ph);
    p->heap_end = want;
    return want;
}

}
