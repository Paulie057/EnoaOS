// EnoaOS kernel entry point.
#include "../common/bootinfo.h"
#include "arch/x86_64/cpu.h"
#include "arch/x86_64/gdt.h"
#include "arch/x86_64/idt.h"
#include "arch/x86_64/pic.h"
#include "drivers/console.h"
#include "drivers/keyboard.h"
#include "drivers/serial.h"
#include "lib/print.h"
#include "mm/pmm.h"
#include "panic.h"
#include "shell.h"

using ctor_fn = void (*)();
extern "C" ctor_fn __init_array_start[], __init_array_end[];

static void ok(const char* what) {
    kset_color(color::GREY);  kprintf("  [");
    kset_color(color::GREEN); kprintf(" OK ");
    kset_color(color::GREY);  kprintf("] ");
    kreset_color();           kprintf("%s\n", what);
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
    kprintf("  v0.1 \"Genesis\"  -  x86_64  -  (c) EnoaSoft\n\n");
    kreset_color();
}

static void on_breakpoint(InterruptFrame* f) {
    kset_color(color::YELLOW);
    kprintf("  #BP breakpoint na RIP=0x%lx - IDT funguje.\n", f->rip);
    kreset_color();
}

extern "C" [[noreturn]] void kmain(enoa::BootInfo* bi) {
    serial::init();
    serial::write("\r\n[EnoaOS] kernel start\r\n");
    if (bi->magic != enoa::BOOTINFO_MAGIC) cpu::halt_forever();

    for (ctor_fn* c = __init_array_start; c < __init_array_end; c++) (*c)();

    console::init(bi->fb);
    console::set_status("EnoaOS 0.1", "boot...");
    logo();

    gdt::init();                ok("GDT + TSS");
    idt::init();
    idt::set_exception_handler(3, on_breakpoint);
    ok("IDT (48 vektoru, #DF na IST1)");

    pmm::init(bi);
    {
        char msg[96];
        ksnprintf(msg, sizeof(msg), "PMM: %lu MiB pouzitelne, %lu MiB volne",
                  pmm::total_bytes() >> 20, pmm::free_bytes() >> 20);
        ok(msg);
    }

    pic::init();                ok("PIC 8259 premapovan na 32-47");
    pit::init();                ok("PIT 100 Hz");
    keyboard::init();           ok("PS/2 klavesnice");
    cpu::sti();

    asm volatile("int3");       // self-test of the exception path

    shell::run(bi);
}
