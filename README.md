# EnoaOS

Hobby operační systém od nuly — vlastní UEFI bootloader + C++20 kernel pro x86_64. (c) EnoaSoft

## Stav (v0.1 "Genesis")

**EnoaBoot** (`boot/`) – UEFI aplikace (PE32+), žádné gnu-efi, vlastní `efi.h`
- nastaví GOP video mód (max 1280×800)
- načte `\EnoaOS\kernel.elf` (ELF64) ze stejného FAT oddílu
- postaví 4-úrovňové stránkování: identity map, HHDM `0xFFFF800000000000`, kernel na `0xFFFFFFFF80000000`
- ExitBootServices, převod memory mapy do vlastního formátu, skok do kernelu s `BootInfo*`

**Kernel** (`kernel/`)
- sériový port COM1 (log), framebuffer konzole s 8×16 fontem, stavový řádek, scrolling
- `kprintf` / `ksnprintf`
- GDT + TSS (IST1 pro double fault), IDT, výjimky s panic obrazovkou (registry, CR2, backtrace)
- PMM – bitmapový alokátor fyzických stránek
- PIC 8259, PIT 100 Hz, PS/2 klávesnice (US)
- shell: `help about mem memmap cpu uptime alloc peek echo int3 crash reboot clear`

## Build

Potřeba: `clang`, `lld`, `nasm`, `python3` + Pillow, `mtools`, `dosfstools`, `qemu-system-x86`, `ovmf`.

```sh
sudo apt install clang lld nasm mtools dosfstools qemu-system-x86 ovmf python3-pil
make          # build/enoaos.img
make run      # QEMU + OVMF, sériový log v terminálu
make debug    # QEMU čeká na gdb (target remote :1234, symbol-file build/kernel.elf)
```

Na jiném distru uprav `OVMF_CODE` / `OVMF_VARS` v Makefile.
Na reálném HW: zapiš `build/enoaos.img` na USB (`dd`) a bootuj v UEFI režimu (bez Secure Boot).

## Struktura

```
common/bootinfo.h      boot protokol (sdílený bootloader <-> kernel)
boot/efi.h, main.cpp   EnoaBoot
kernel/arch/x86_64/    entry, GDT, IDT, ISR stuby, PIC/PIT, CPU helpery
kernel/drivers/        serial, console, keyboard
kernel/mm/             PMM
kernel/lib/            string, print
kernel/shell.cpp       interaktivní shell
tools/mkfont.py        generuje bitmapový font z DejaVu Sans Mono
```

## Roadmapa

1. **VMM** – správa page tables v kernelu, odstranit identity map, mapování MMIO na vyžádání
2. **Heap** – `kmalloc`/`kfree` (slab nebo buddy), `operator new/delete`
3. **ACPI + APIC** – parsování MADT, LAPIC timer, IOAPIC místo PIC, SMP (AP trampolína v low 1 MiB)
4. **Multitasking** – kernel thready, context switch, scheduler (round-robin → priority)
5. **Userspace** – ring 3, `syscall`/`sysret`, ELF loader, první program
6. **Úložiště + VFS** – AHCI/NVMe nebo virtio-blk, FAT32 → vlastní FS
7. **Ovladače** – PCI enumerace, virtio-net, USB (xHCI)
8. **GUI** – compositor nad framebufferem, okna, myš
