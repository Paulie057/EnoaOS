// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// EnoaBoot - UEFI bootloader for EnoaOS.
//
// 1. sets a GOP video mode
// 2. loads \EnoaOS\kernel.elf from the boot volume
// 3. builds 4-level page tables: identity map + HHDM + higher-half kernel
// 4. exits boot services, converts the memory map
// 5. switches CR3 / stack and jumps to the kernel with a BootInfo*
#include "efi.h"
#include "../common/bootinfo.h"

using namespace enoa;

// ------------------------------------------------------------------ libc bits
extern "C" {
void* memset(void* d, int c, size_t n) { auto p = (uint8_t*)d; while (n--) *p++ = (uint8_t)c; return d; }
void* memcpy(void* d, const void* s, size_t n) { auto a = (uint8_t*)d; auto b = (const uint8_t*)s; while (n--) *a++ = *b++; return d; }
int   memcmp(const void* x, const void* y, size_t n) {
    auto a = (const uint8_t*)x, b = (const uint8_t*)y;
    for (; n; n--, a++, b++) if (*a != *b) return *a - *b;
    return 0;
}
}

// ------------------------------------------------------------------ globals
static EFI_SYSTEM_TABLE*  ST;
static EFI_BOOT_SERVICES* BS;
static EFI_HANDLE         IMAGE;

static void print(const CHAR16* s) { ST->ConOut->OutputString(ST->ConOut, s); }

static void print_hex(uint64_t v) {
    CHAR16 buf[19]; buf[0] = L'0'; buf[1] = L'x';
    for (int i = 0; i < 16; i++) { int n = (v >> ((15 - i) * 4)) & 0xF; buf[2 + i] = (CHAR16)(n < 10 ? L'0' + n : L'A' + n - 10); }
    buf[18] = 0; print(buf);
}

static void print_dec(uint64_t v) {
    CHAR16 buf[21]; int i = 20; buf[i] = 0;
    do { buf[--i] = (CHAR16)(L'0' + v % 10); v /= 10; } while (v);
    print(buf + i);
}

[[noreturn]] static void fail(const CHAR16* msg, EFI_STATUS st = 0) {
    ST->ConOut->SetAttribute(ST->ConOut, 0x0C);
    print(L"\r\n[EnoaBoot] CHYBA: "); print(msg);
    if (st) { print(L" (status "); print_hex(st); print(L")"); }
    print(L"\r\n");
    for (;;) BS->Stall(1000000);
}

static void step(const CHAR16* msg) {
    ST->ConOut->SetAttribute(ST->ConOut, 0x0B); print(L"  * ");
    ST->ConOut->SetAttribute(ST->ConOut, 0x07); print(msg); print(L"\r\n");
}

static uint64_t alloc_pages(UINTN n) {
    EFI_PHYSICAL_ADDRESS addr = 0;
    // Some EDK2-based firmware indexes private memory types incorrectly during
    // ExitBootServices. Use the standard loader type and reserve it explicitly
    // in convert_type so PMM cannot recycle the kernel, stack, tables or initrd.
    EFI_STATUS st = BS->AllocatePages(AllocateAnyPages, EfiLoaderData, n, &addr);
    if (EFI_ERROR(st)) fail(L"AllocatePages", st);
    memset((void*)addr, 0, n * 4096);
    return addr;
}

// ------------------------------------------------------------------ ELF
struct Elf64_Ehdr {
    uint8_t  e_ident[16]; uint16_t e_type, e_machine; uint32_t e_version;
    uint64_t e_entry, e_phoff, e_shoff; uint32_t e_flags;
    uint16_t e_ehsize, e_phentsize, e_phnum, e_shentsize, e_shnum, e_shstrndx;
};
struct Elf64_Phdr {
    uint32_t p_type, p_flags; uint64_t p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_align;
};
constexpr uint32_t PT_LOAD = 1;

// ------------------------------------------------------------------ paging
constexpr uint64_t PTE_P = 1, PTE_W = 2, PTE_PS = 0x80;
constexpr uint64_t ADDR_MASK = 0x000FFFFFFFFFF000ULL;

static uint64_t* pt_pool;
static uint64_t  pt_used, pt_cap;

static uint64_t* new_table() {
    if (pt_used >= pt_cap) fail(L"page table pool vycerpan");
    uint64_t* t = pt_pool + pt_used * 512; pt_used++;
    return t; // pool is pre-zeroed
}

static uint64_t* next_level(uint64_t* table, int idx) {
    if (!(table[idx] & PTE_P)) table[idx] = (uint64_t)new_table() | PTE_P | PTE_W;
    return (uint64_t*)(table[idx] & ADDR_MASK);
}

static void map_2m(uint64_t* pml4, uint64_t virt, uint64_t phys) {
    uint64_t* pdpt = next_level(pml4, (virt >> 39) & 511);
    uint64_t* pd   = next_level(pdpt, (virt >> 30) & 511);
    pd[(virt >> 21) & 511] = phys | PTE_P | PTE_W | PTE_PS;
}

static void map_4k(uint64_t* pml4, uint64_t virt, uint64_t phys) {
    uint64_t* pdpt = next_level(pml4, (virt >> 39) & 511);
    uint64_t* pd   = next_level(pdpt, (virt >> 30) & 511);
    uint64_t* pt   = next_level(pd,   (virt >> 21) & 511);
    pt[(virt >> 12) & 511] = phys | PTE_P | PTE_W;
}

// ------------------------------------------------------------------ steps
static void setup_gop(BootInfo* bi) {
    EFI_GRAPHICS_OUTPUT_PROTOCOL* gop = nullptr;
    EFI_STATUS st = BS->LocateProtocol(&GOP_GUID, nullptr, (void**)&gop);
    if (EFI_ERROR(st) || !gop) fail(L"GOP neni k dispozici", st);

    // Pick the largest RGB/BGR mode not bigger than 1280x800.
    uint32_t best = gop->Mode->Mode; uint64_t best_px = 0;
    for (uint32_t m = 0; m < gop->Mode->MaxMode; m++) {
        EFI_GRAPHICS_OUTPUT_MODE_INFORMATION* info; UINTN sz;
        if (EFI_ERROR(gop->QueryMode(gop, m, &sz, &info))) continue;
        if (info->PixelFormat > PixelBlueGreenRedReserved8BitPerColor) continue;
        if (info->HorizontalResolution > 1280 || info->VerticalResolution > 800) continue;
        uint64_t px = (uint64_t)info->HorizontalResolution * info->VerticalResolution;
        if (px > best_px) { best_px = px; best = m; }
    }
    if (best != gop->Mode->Mode) gop->SetMode(gop, best);

    auto* info = gop->Mode->Info;
    bi->fb.phys   = gop->Mode->FrameBufferBase;
    bi->fb.virt   = HHDM_BASE + bi->fb.phys;
    bi->fb.width  = info->HorizontalResolution;
    bi->fb.height = info->VerticalResolution;
    bi->fb.pitch  = info->PixelsPerScanLine * 4;
    bi->fb.bpp    = 32;
    bi->fb.format = info->PixelFormat == PixelRedGreenBlueReserved8BitPerColor ? FB_RGBX : FB_BGRX;
}

static uint64_t find_rsdp() {
    uint64_t v1 = 0;
    for (UINTN i = 0; i < ST->NumberOfTableEntries; i++) {
        auto& t = ST->ConfigurationTable[i];
        if (guid_eq(t.VendorGuid, ACPI20_GUID)) return (uint64_t)t.VendorTable;
        if (guid_eq(t.VendorGuid, ACPI10_GUID)) v1 = (uint64_t)t.VendorTable;
    }
    return v1;
}

static EFI_FILE_PROTOCOL* open_root() {
    EFI_LOADED_IMAGE_PROTOCOL* li;
    EFI_STATUS st = BS->HandleProtocol(IMAGE, &LOADED_IMAGE_GUID, (void**)&li);
    if (EFI_ERROR(st)) fail(L"LoadedImage", st);
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL* fs;
    st = BS->HandleProtocol(li->DeviceHandle, &SIMPLE_FS_GUID, (void**)&fs);
    if (EFI_ERROR(st)) fail(L"SimpleFileSystem", st);
    EFI_FILE_PROTOCOL* root;
    st = fs->OpenVolume(fs, &root);
    if (EFI_ERROR(st)) fail(L"OpenVolume", st);
    return root;
}

// Optional RAM disk (live / installer boot): read straight into kernel-owned pages.
static bool load_initrd(BootInfo* bi) {
    EFI_FILE_PROTOCOL* root = open_root();
    EFI_FILE_PROTOCOL* file;
    if (EFI_ERROR(root->Open(root, &file, L"\\EnoaOS\\initrd.img", EFI_FILE_MODE_READ, 0))) { root->Close(root); return false; }
    uint64_t size = 0;
    file->SetPosition(file, 0xFFFFFFFFFFFFFFFFULL);
    file->GetPosition(file, &size);
    file->SetPosition(file, 0);
    uint64_t phys = alloc_pages((size + 4095) / 4096);
    UINTN n = size;
    EFI_STATUS st = file->Read(file, &n, (void*)phys);
    if (EFI_ERROR(st) || n != size) fail(L"cteni initrd.img", st);
    file->Close(file); root->Close(root);
    bi->initrd_phys = phys;
    bi->initrd_size = size;
    return true;
}

static void* read_file(const CHAR16* path, UINTN* out_size) {
    EFI_LOADED_IMAGE_PROTOCOL* li;
    EFI_STATUS st = BS->HandleProtocol(IMAGE, &LOADED_IMAGE_GUID, (void**)&li);
    if (EFI_ERROR(st)) fail(L"LoadedImage", st);
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL* fs;
    st = BS->HandleProtocol(li->DeviceHandle, &SIMPLE_FS_GUID, (void**)&fs);
    if (EFI_ERROR(st)) fail(L"SimpleFileSystem", st);
    EFI_FILE_PROTOCOL* root; EFI_FILE_PROTOCOL* file;
    st = fs->OpenVolume(fs, &root);
    if (EFI_ERROR(st)) fail(L"OpenVolume", st);
    st = root->Open(root, &file, path, EFI_FILE_MODE_READ, 0);
    if (EFI_ERROR(st)) fail(L"nelze otevrit \\EnoaOS\\kernel.elf", st);

    uint64_t size = 0;
    file->SetPosition(file, 0xFFFFFFFFFFFFFFFFULL);
    file->GetPosition(file, &size);
    file->SetPosition(file, 0);

    void* buf;
    st = BS->AllocatePool(EfiLoaderData, size, &buf);
    if (EFI_ERROR(st)) fail(L"AllocatePool", st);
    UINTN n = size;
    st = file->Read(file, &n, buf);
    if (EFI_ERROR(st) || n != size) fail(L"cteni kernelu", st);
    file->Close(file); root->Close(root);
    *out_size = size;
    return buf;
}

static uint32_t convert_type(uint32_t t) {
    switch (t) {
        case EfiLoaderCode:
        case EfiBootServicesCode: case EfiBootServicesData:
        case EfiConventionalMemory: return MEM_USABLE;
        case EfiACPIReclaimMemory:  return MEM_ACPI_RECLAIM;
        case EfiACPIMemoryNVS:      return MEM_ACPI_NVS;
        case EfiLoaderData: case EfiEnoaKernel: return MEM_KERNEL;
        default:                    return MEM_RESERVED;
    }
}

// ------------------------------------------------------------------ entry
extern "C" EFI_STATUS EFIAPI efi_main(EFI_HANDLE image, EFI_SYSTEM_TABLE* st) {
    ST = st; BS = st->BootServices; IMAGE = image;
    BS->SetWatchdogTimer(0, 0, 0, nullptr);
    ST->ConOut->ClearScreen(ST->ConOut);
    ST->ConOut->SetAttribute(ST->ConOut, 0x0E);
    print(L"EnoaBoot 0.2 - EnoaSoft\r\n\r\n");

    // Boot info lives in kernel-owned memory so it survives ExitBootServices.
    uint64_t bi_phys = alloc_pages(1);
    auto* bi = (BootInfo*)bi_phys;
    bi->magic = BOOTINFO_MAGIC;
    bi->hhdm_base = HHDM_BASE;
    const char name[] = "EnoaBoot 0.2";
    memcpy(bi->bootloader, name, sizeof(name));

    setup_gop(bi);
    step(L"Grafika (GOP) nastavena");
    bi->rsdp_phys = find_rsdp();

    // ---- kernel ----
    UINTN ksize; uint8_t* kfile = (uint8_t*)read_file(L"\\EnoaOS\\kernel.elf", &ksize);
    auto* eh = (Elf64_Ehdr*)kfile;
    if (memcmp(eh->e_ident, "\x7f" "ELF", 4) || eh->e_ident[4] != 2 || eh->e_machine != 0x3E)
        fail(L"kernel.elf neni x86_64 ELF64");

    uint64_t vmin = ~0ULL, vmax = 0;
    for (int i = 0; i < eh->e_phnum; i++) {
        auto* ph = (Elf64_Phdr*)(kfile + eh->e_phoff + i * eh->e_phentsize);
        if (ph->p_type != PT_LOAD || !ph->p_memsz) continue;
        if (ph->p_vaddr < vmin) vmin = ph->p_vaddr;
        if (ph->p_vaddr + ph->p_memsz > vmax) vmax = ph->p_vaddr + ph->p_memsz;
    }
    vmin &= ~0xFFFULL; vmax = (vmax + 0xFFF) & ~0xFFFULL;
    uint64_t kpages = (vmax - vmin) / 4096;
    uint64_t kphys  = alloc_pages(kpages);
    for (int i = 0; i < eh->e_phnum; i++) {
        auto* ph = (Elf64_Phdr*)(kfile + eh->e_phoff + i * eh->e_phentsize);
        if (ph->p_type != PT_LOAD) continue;
        memcpy((void*)(kphys + ph->p_vaddr - vmin), kfile + ph->p_offset, ph->p_filesz);
    }
    uint64_t kentry = eh->e_entry;
    bi->kernel_phys = kphys; bi->kernel_virt = vmin; bi->kernel_size = vmax - vmin;
    step(L"Kernel nacten"); print(L"      "); print_dec((vmax - vmin) / 1024); print(L" KiB @ "); print_hex(vmin); print(L"\r\n");

    if (load_initrd(bi)) {
        step(L"RAM disk nacten (live / instalace)");
        print(L"      "); print_dec(bi->initrd_size / 1024); print(L" KiB\r\n");
    }

    // ---- stack (64 KiB) + memory map output buffer ----
    constexpr uint64_t STACK_PAGES = 16;
    uint64_t stack_phys = alloc_pages(STACK_PAGES);
    constexpr uint64_t MAP_PAGES = 8;
    uint64_t map_out = alloc_pages(MAP_PAGES);
    uint64_t map_cap = MAP_PAGES * 4096 / sizeof(MemRegion);

    // ---- probe memory map for highest physical address ----
    UINTN msize = 0, mkey, dsize; uint32_t dver;
    BS->GetMemoryMap(&msize, nullptr, &mkey, &dsize, &dver);
    msize += 32 * dsize;
    EFI_MEMORY_DESCRIPTOR* mmap;
    if (EFI_ERROR(BS->AllocatePool(EfiLoaderData, msize, (void**)&mmap))) fail(L"AllocatePool mmap");
    UINTN tmp = msize;
    EFI_STATUS s = BS->GetMemoryMap(&tmp, mmap, &mkey, &dsize, &dver);
    if (EFI_ERROR(s)) fail(L"GetMemoryMap", s);
    uint64_t max_phys = 0x100000000ULL; // at least 4 GiB (MMIO, framebuffer)
    for (UINTN off = 0; off < tmp; off += dsize) {
        auto* d = (EFI_MEMORY_DESCRIPTOR*)((uint8_t*)mmap + off);
        if (d->Type == EfiMemoryMappedIO || d->Type == EfiMemoryMappedIOPortSpace ||
            d->Type == EfiReservedMemoryType) continue;   // high MMIO is mapped on demand later
        uint64_t end = d->PhysicalStart + d->NumberOfPages * 4096;
        if (end > max_phys) max_phys = end;
    }
    uint64_t fb_end = bi->fb.phys + (uint64_t)bi->fb.pitch * bi->fb.height;
    if (fb_end > max_phys) max_phys = fb_end;
    uint64_t gibs = (max_phys + (1ULL << 30) - 1) >> 30;

    // ---- page tables ----
    pt_cap = 1 + gibs + (gibs + 511) / 512 + 3 + (kpages + 511) / 512 + 8;
    pt_pool = (uint64_t*)alloc_pages(pt_cap);
    pt_used = 0;
    uint64_t* pml4 = new_table();
    for (uint64_t a = 0; a < gibs << 30; a += 2ULL << 20) map_2m(pml4, a, a);   // identity
    for (int i = 0; i < 256; i++) if (pml4[i]) pml4[256 + i] = pml4[i];          // HHDM shares tables
    for (uint64_t p = 0; p < kpages; p++) map_4k(pml4, vmin + p * 4096, kphys + p * 4096);
    bi->pml4_phys = (uint64_t)pml4;
    step(L"Strankovani pripraveno"); print(L"      HHDM pokryva "); print_dec(gibs); print(L" GiB\r\n");

    step(L"Spoustim kernel...");

    // ---- exit boot services (retry if the map changed) ----
    for (int tries = 0;; tries++) {
        tmp = msize;
        s = BS->GetMemoryMap(&tmp, mmap, &mkey, &dsize, &dver);
        if (EFI_ERROR(s)) fail(L"GetMemoryMap", s);
        s = BS->ExitBootServices(IMAGE, mkey);
        if (!EFI_ERROR(s)) break;
        if (tries > 4) fail(L"ExitBootServices", s);
    }
    // No firmware services from here on.
    asm volatile("cli");

    // ---- convert + merge memory map ----
    auto* out = (MemRegion*)map_out; uint64_t n = 0;
    for (UINTN off = 0; off < tmp && n < map_cap; off += dsize) {
        auto* d = (EFI_MEMORY_DESCRIPTOR*)((uint8_t*)mmap + off);
        uint32_t t = convert_type(d->Type);
        uint64_t base = d->PhysicalStart, len = d->NumberOfPages * 4096;
        if (n && out[n - 1].type == t && out[n - 1].base + out[n - 1].length == base) { out[n - 1].length += len; continue; }
        out[n++] = MemRegion{base, len, t, 0};
    }
    bi->mem_count = n;
    bi->mem_regions = HHDM_BASE + map_out;

    uint64_t stack_top = HHDM_BASE + stack_phys + STACK_PAGES * 4096;
    uint64_t bi_virt   = HHDM_BASE + bi_phys;
    asm volatile(
        "mov %0, %%cr3\n\t"
        "mov %1, %%rsp\n\t"
        "xor %%rbp, %%rbp\n\t"
        "jmp *%2\n\t"
        :: "r"((uint64_t)pml4), "r"(stack_top), "r"(kentry), "D"(bi_virt) : "memory");
    __builtin_unreachable();
}
