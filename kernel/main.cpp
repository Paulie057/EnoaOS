// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// EnoaOS kernel entry point.
#include "sys/slots.h"
#include "../common/bootinfo.h"
#include "../common/boot_volume.h"
#include "arch/x86_64/acpi.h"
#include "arch/x86_64/apic.h"
#include "arch/x86_64/cpu.h"
#include "arch/x86_64/fpu.h"
#include "arch/x86_64/gdt.h"
#include "arch/x86_64/idt.h"
#include "drivers/ahci.h"
#include "drivers/audio.h"
#include "drivers/block.h"
#include "drivers/console.h"
#include "drivers/pci.h"
#include "drivers/xhci.h"
#include "arch/x86_64/smp.h"
#include "drivers/nvme.h"
#include "drivers/rtc.h"
#include "net/network.h"
#include "drivers/ramdisk.h"
#include "sys/system.h"
#include "fs/fat32.h"
#include "fs/vfs.h"
#include "drivers/keyboard.h"
#include "drivers/mouse.h"
#include "drivers/serial.h"
#include "lib/print.h"
#include "lib/sync.h"
#include "mm/heap.h"
#include "lib/string.h"
#include "mm/pmm.h"
#include "mm/vmm.h"
#include "panic.h"
#include "proc/syscall.h"
#include "sched/sched.h"
#include "sched/timer.h"
#include "shell.h"
#include "version.h"
#include "sys/appearance.h"
#include "sys/license.h"
#include "sys/activation.h"
#include "sys/update_channel.h"

using ctor_fn = void (*)();
extern "C" ctor_fn __init_array_start[], __init_array_end[];

static void ok(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
static void ok(const char* fmt, ...) {
    char msg[128];
    va_list ap; va_start(ap, fmt);
    kvsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    kset_color(color::GREY);  kprintf("  [");
    kset_color(color::GREEN); kprintf(" OK ");
    kset_color(color::GREY);  kprintf("] ");
    kreset_color();           kprintf("%s\n", msg);
}

static void logo() {
    static const char* art[] = {
        " ______                    ____   _____ ",
        "|  ____|                  / __ \\ / ____|",
        "| |__   _ __   ___   __ _| |  | | (___  ",
        "|  __| | '_ \\ / _ \\ / _` | |  | |\\___ \\ ",
        "| |____| | | | (_) | (_| | |__| |____) |",
        "|______|_| |_|\\___/ \\__,_|\\____/|_____/ ",
    };
    static const unsigned grad[] = {0xFFB86C, 0xFFA05C, 0xFF8A5C, 0xFF6A7A, 0xFF6AC1, 0xD97AFF};
    kprintf("\n");
    for (int i = 0; i < 6; i++) { kset_color(grad[i]); kprintf("  %s\n", art[i]); }
    kset_color(color::GREY);
    kprintf("  v%s \"%s\"  -  x86_64  -  (c) EnoaSoft\n\n", ENOA_VERSION, ENOA_CODENAME);
    kreset_color();
}

static void on_breakpoint(InterruptFrame* f) {
    kset_color(color::YELLOW);
    kprintf("  #BP breakpoint na RIP=0x%lx - IDT funguje.\n", f->rip);
    kreset_color();
}

// Kernel thread: refreshes the status bar once a second.
static void statusd(void*) {
    bool wireless=false;
    for(int i=0;i<pci::count();i++){
        const auto& d=pci::get(i);
        if(d.class_code==2&&d.subclass==0x80)wireless=true;
    }
    auto previous=sched::cpu_sample();
    static console::TaskSnapshot tasks{};
    for (;;) {
        auto current=sched::cpu_sample();
        uint64_t total=current.total-previous.total,busy=current.busy-previous.busy;
        previous=current;
        tasks.cpu_valid=total!=0;
        tasks.cpu_percent=total?unsigned(busy*100/total):0;
        if(tasks.cpu_percent>100)tasks.cpu_percent=100;
        tasks.ram_used=pmm::used_bytes();tasks.ram_total=pmm::total_bytes();
        ksnprintf(tasks.memory,sizeof(tasks.memory),"%lu / %lu MiB",tasks.ram_used>>20,tasks.ram_total>>20);
        if(tasks.cpu_valid)ksnprintf(tasks.cpu,sizeof(tasks.cpu),"%u %%",tasks.cpu_percent);
        else ksnprintf(tasks.cpu,sizeof(tasks.cpu),"--");
        tasks.count=0;
        sched::for_each([](Thread* t,void* context){
            auto& out=*static_cast<console::TaskSnapshot*>(context);
            if(t->state==ThreadState::Dead||out.count>=console::TASK_ROWS_MAX)return;
            auto& row=out.rows[out.count++];
            ksnprintf(row.id,sizeof(row.id),"%lu",t->id);
            ksnprintf(row.name,sizeof(row.name),"%s",t->name);
            ksnprintf(row.state,sizeof(row.state),"%s",sched::state_name(t->state));
            ksnprintf(row.cpu_ms,sizeof(row.cpu_ms),"%lu",t->cpu_ticks*(1000/timer::HZ));
            row.kernel=t->proc==nullptr;
        },&tasks);
        uint64_t s = timer::uptime_ms() / 1000;
        char right[96];
        ksnprintf(right, sizeof(right), "RAM %lu/%lu MiB  |  heap %lu KiB  |  %02lu:%02lu:%02lu",
                  pmm::used_bytes() >> 20, pmm::total_bytes() >> 20, heap::stats().used >> 10,
                  s / 3600, (s / 60) % 60, s % 60);
        auto now=rtc::now();
        char clock[16];
        ksnprintf(clock,sizeof(clock),"%02u:%02u UTC",unsigned(now.hour),unsigned(now.minute));
        {
            IrqGuard g;
            console::set_indicators(network::status(),clock);
            char date[16];ksnprintf(date,sizeof(date),"%02u.%02u.%04u",unsigned(now.day),unsigned(now.month),unsigned(now.year));
            console::set_tray(date,wireless,audio::available());
            console::set_tasks(tasks);
            char left[48];
            ksnprintf(left, sizeof(left), "EnoaOS %s %s | %s", ENOA_VERSION, license::edition_name(license::current().edition),
                      keyboard::layout() == keyboard::Layout::CZ ? "CZ" : "US");
            console::set_status(left, right);
        }
        sched::sleep_ms(1000);
    }
}

// Render animation frames from a regular kernel thread, never the timer IRQ.
static void desktopd(void*) {
    for (;;) {
        bool active;
        {
            IrqGuard guard;
            console::animation_tick();
            active=console::animation_pending();
        }
        // Keep 25 Hz during movement; at rest poll only ~8 times/sec.
        sched::sleep_ms(active?40:120);
    }
}

extern "C" [[noreturn]] void kmain(enoa::BootInfo* bi) {
    serial::init();
    serial::write("\r\n[EnoaOS] kernel start\r\n");
    if (bi->magic != enoa::BOOTINFO_MAGIC) { serial::write("[EnoaOS] CHYBA: neplatne informace od zavadece\r\n"); cpu::halt_forever(); }
    {   // first acknowledgement: what the kernel received (pairs with "[EnoaBoot 8/8]")
        char line[200];
        uint64_t usable = 0;
        auto* r = (const enoa::MemRegion*)bi->mem_regions;
        for (uint64_t i = 0; i < bi->mem_count; i++) if (r[i].type == enoa::MEM_USABLE) usable += r[i].length;
        ksnprintf(line, sizeof(line), "[EnoaOS] prevzato od zavadece: mapa %lu oblasti, %lu MiB volne, obraz %ux%u, RSDP 0x%lx\r\n",
                  bi->mem_count, usable >> 20, bi->fb.width, bi->fb.height, bi->rsdp_phys);
        serial::write(line);
    }

    console::init(bi->fb);
    console::set_status("EnoaOS " ENOA_VERSION, "boot...");
    logo();

    gdt::init();                ok("GDT + TSS");
    idt::init();
    idt::set_handler(3, on_breakpoint);
    ok("IDT (256 vektoru, #DF na IST1)");

    pmm::init(bi);
    ok("PMM: %lu MiB pouzitelne", pmm::total_bytes() >> 20);
    vmm::init(bi);
    ok("VMM: vlastni PML4, identity map zrusena, W^X kernelu%s", vmm::nx_supported() ? " (NX)" : "");
    heap::init();
    for (ctor_fn* c = __init_array_start; c < __init_array_end; c++) (*c)();
    ok("Heap: kmalloc/new na 0x%lx", vmm::HEAP_BASE);

    acpi::init(bi);
    ok("ACPI %s: %u CPU, %u IOAPIC, %u tabulek", acpi::info().oem, acpi::info().cpu_count,
       acpi::info().ioapic_count, acpi::info().table_count);
    lapic::init();
    ioapic::init();
    ok("APIC: LAPIC id %u, IOAPIC %u GSI, PIC vypnut", lapic::id(), ioapic::gsi_count());

    fpu::init();                ok("FPU/SSE (fxsave pri prepnuti)");
    sched::init();
    timer::init();
    ok("Scheduler + LAPIC timer %u Hz (%u tiku/ms)", timer::HZ, lapic::timer_ticks_per_ms());
    const auto& power=acpi::info().power;
    if(!power.legacy_i8042_allowed()){
        ok("i8042: skipped (firmware absent)");
    }else if(cpu::inb(0x64)==0xff){
        ok("i8042: skipped (unresponsive)");
    }else{
        keyboard::init();ok("PS/2 klavesnice pres IOAPIC");
        ok("PS/2 mys: %s",mouse::init()?"pripravena":"nenalezena");
    }
    syscall::init();            ok("syscall/sysret, ring 3");
    cpu::sti();

    asm volatile("int3");       // self-test of the exception path

    pci::init();
    ok("PCI: %d zarizeni", pci::count());
    audio::init();
    int usb = xhci::init();
    ok("USB: %d xHCI radic(u)%s", usb, usb ? ", klavesnice a mysi se pripojuji na pozadi" : "");
    int disks = ahci::init();
    int nvmes = nvme::init();
    ok("Disky: %d SATA, %d NVMe, %d blokovych zarizeni", disks, nvmes, block::count());
    if (bi->initrd_size) {                      // booted from the ISO: live system in RAM
        BlockDevice* rd = ramdisk::create(bi->initrd_phys, bi->initrd_size);
        if (auto* fs = fat32::probe(rd) ? fat32::mount(rd) : nullptr) {
            vfs::mount_root(fs, rd->name);
            sys_info::set_live(true);
            ok("VFS: / = ram0 (live system, %lu MiB v RAM)", bi->initrd_size >> 20);
        }
    }
    // Never fall back to an arbitrary FAT32 volume on a physical PC.
    // Probe only; do not create files or initialize slots on candidate volumes.
    // Prefer firmware-provided GPT identity; old bootloaders fall back to a unique kernel marker.
    if(!vfs::root_fs()&&!bi->initrd_size){
        BlockDevice* candidate=nullptr;
        bool identified=boot_volume::equal(bi->_pad,boot_volume::TAG,sizeof bi->_pad)&&
                        boot_volume::nonzero(bi->boot_partition_guid,16);
        if(identified)ok("VFS: GPT boot partition identity available");
        unsigned identity_matches=0;
        const char* kernel=bi->slot==enoa::bootstate::SLOT_A?"/EnoaOS/slots/a/kernel.elf":
                           bi->slot==enoa::bootstate::SLOT_B?"/EnoaOS/slots/b/kernel.elf":"/EnoaOS/kernel.elf";
        for(int i=0;i<block::count();i++){
            auto* d=block::get(i);
            if(!d)continue;
            if(identified){
                if(!boot_volume::equal(d->partition_guid,bi->boot_partition_guid,16))continue;
                if(++identity_matches>1)panic("VFS: multiple EnoaOS root candidates; duplicate GPT identity");
            }
            // 4Kn partition views are read-only; do not boot a writable system from them.
            if(!boot_volume::installer_sector_supported(d->logical_block)){
                if(identified)kprintf("  VFS: identified root uses unsupported native sector size\n");
                continue;
            }
            if(!fat32::probe(d))continue;
            auto* fs=fat32::mount(d);
            if(!fs)continue;
            if(!vfs::mount_root(fs,d->name)){delete fs;continue;}
            vfs::Inode marker;
            bool match=vfs::lookup(kernel,marker)&&!marker.dir&&marker.size>0;
            delete vfs::unmount_root();
            if(!match)continue;
            if(candidate)panic("VFS: multiple EnoaOS root candidates; disconnect other system disks and reboot");
            candidate=d;
        }
        if(candidate){
            auto* fs=fat32::mount(candidate);
            if(fs&&vfs::mount_root(fs,candidate->name)){
                ok("VFS: / = %s (fat32, %lu MiB)",candidate->name,fs->total_bytes()>>20);
                slots::init(bi);
            }else if(fs)delete fs;
        }
    }
    if(!vfs::root_fs())panic("VFS: no matching EnoaOS root; foreign disks not selected; boot recovery USB");

    // Other CPU cores, unless \EnoaOS\boot.cfg says smp=off (a safety switch for new hardware)
    {
        bool off = false;
        uint8_t* cfg; uint64_t n;
        if (vfs::read_all("/EnoaOS/boot.cfg", &cfg, &n)) {
            for (uint64_t i = 0; i + 7 <= n; i++) if (!memcmp(cfg + i, "smp=off", 7)) off = true;
            kfree(cfg);
        }
        int online = off ? 1 : smp::start();
        ok("SMP: %d z %u jader bezi%s", online, acpi::info().cpu_count,
           off ? " (smp=off v boot.cfg)" : online > 1 ? " (programy, planovac a pamet paralelne)" : "");
    }

    if(vfs::root_fs() && bundles::ensure_layout()) {
        kprintf("  [VAROVANI] aplikacni adresare nelze pripravit\n");
    }
    license::init();
    appearance::apply_at_boot();
    {
        const license::Info& li = license::current();
        if (li.valid) ok("Licence: EnoaOS %s (%s)%s", license::edition_name(li.edition), li.licensee,
                         license::dev_key() ? " [DEV KEY]" : "");
        else ok("Licence: EnoaOS Free%s%s", li.problem ? " - " : "", li.problem ? li.problem : "");
    }

    network::init();
    if (!sys_info::live()) { activation::start_background(); update_channel::start_background(); }
    sched::spawn_kernel("statusd", statusd, nullptr);
    sched::spawn_kernel("desktopd", desktopd, nullptr);
    shell::run(bi);
}
