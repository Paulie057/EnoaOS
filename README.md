# EnoaOS

Hobby operační systém od nuly — vlastní UEFI bootloader + C++20 kernel pro x86_64. (c) EnoaSoft

## Stav (v0.2 "Genesis")

**EnoaBoot** (`boot/`) – UEFI aplikace (PE32+), žádné gnu-efi, vlastní `efi.h`
- nastaví GOP video mód, načte `\EnoaOS\kernel.elf`, postaví stránkování (HHDM + higher-half kernel)
- ExitBootServices, převod memory mapy, skok do kernelu s `BootInfo*`

**Kernel** (`kernel/`)
- **paměť**: PMM (bitmapa), VMM (vlastní PML4, bez identity mapy, W^X sekcí kernelu, NX), heap `kmalloc`/`new`
- **CPU/přerušení**: GDT + TSS, IDT 256 vektorů, ACPI (MADT, FADT, S5), LAPIC + timer, IOAPIC, PIC vypnut
- **multitasking**: kernel thready, preemptivní round-robin (50 ms), sleep, wait queues, reaper
- **userspace**: ring 3, `syscall`/`sysret`, procesy s vlastním adresním prostorem, ELF loader,
  pád procesu nezabije kernel, Ctrl+C / `kill`
- **ovladače**: framebuffer konzole + stavový řádek, COM1, PS/2 klávesnice
- **shell**: `help ls run bg ps kill mem memmap cpu acpi uptime alloc heaptest peek echo clear int3 crash reboot shutdown`

**Userspace** (`user/`) – `libenoa` (syscall wrappery, printf, read_line) + programy
`hello`, `bounce`, `primes`, `crash`, `spawner`. Programy se zatím vkládají do kernelu (`user_blobs.asm`).
ABI syscallů je v `common/syscalls.h`.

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
common/                bootinfo.h (boot protokol), syscalls.h (ABI)
boot/                  EnoaBoot (UEFI)
kernel/arch/x86_64/    entry, GDT, IDT, ISR, ACPI, APIC, PIT/PIC
kernel/mm/             pmm, vmm, heap
kernel/sched/          scheduler, context switch, timer
kernel/proc/           procesy, ELF loader, syscally
kernel/drivers/        console, serial, keyboard
kernel/shell.cpp       vestavěný shell
user/                  libenoa + ukázkové programy
tools/mkfont.py        bitmapový font z DejaVu Sans Mono
```

## Vize

Vývojářský OS EnoaSoft (web, hry, mobil). Postaveno kompletně na vlastním kernelu.

**Licencování** (plán): účet se zakládá v instalátoru; licence = klíč podepsaný privátním klíčem EnoaSoft
(Ed25519), který OS ověří i offline + online aktivace na serveru EnoaSoft, který hlídá počet míst.
- **Free** – watermark „Aktivujte licenci“ vpravo dole, výzvy k upgradu, zamčená tapeta
- **Osobní** – plné funkce pro jednoho uživatele
- **Firemní** – N míst, správa přes aktivační server
- **EnoaSoft** – firemní (např. 10 míst) + v instalátoru volba Enoa Engine a předinstalované aplikace

## Roadmapa

1. ~~VMM, heap~~ · ~~ACPI + APIC~~ · ~~multitasking~~ · ~~userspace + syscally~~ (v0.2)
2. **FPU/SSE** – ukládání stavu při přepnutí (fxsave/xsave), userspace bez `-mgeneral-regs-only`
3. **Úložiště + VFS** – PCI, AHCI/NVMe/virtio-blk, FAT32 → vlastní FS, programy z disku místo vkládání
4. **SMP** – AP trampolína, per-CPU data (`swapgs`), spinlocky
5. **libc + toolchain** – port libc (mlibc / vlastní), `fork`/`exec`, signály, pipes, terminál
6. **Síť** – virtio-net / e1000, TCP/IP, TLS (potřeba pro online aktivaci licencí)
7. **Krypto + licence** – SHA-512, Ed25519, licenční služba, uživatelské účty
8. **GUI** – compositor, okna, myš, desktop s watermarkem a tapetou podle licence
9. **Instalátor** – rozdělení disku, účet, licenční klíč, volitelné balíčky (Enoa Engine)
10. **Vývojářské nástroje** – port clang/LLVM, git, editor, později běhová prostředí (Node, …)
