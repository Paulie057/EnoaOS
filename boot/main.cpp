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
#include "elf_check.h"
#include "memmap.h"
#include "../kernel/lib/ed25519.h"
#include "../common/bootstate.h"
#include "../common/bootinfo.h"
#include "../common/boot_volume.h"
#include "../common/firmware_validation.h"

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

// COM1 output for the time after ExitBootServices. Before that the firmware
// itself copies the console to the serial port where it is configured to
// (OVMF does); writing there too would interleave the two copies.
static inline void outb(uint16_t port, uint8_t v) { asm volatile("outb %0, %1" :: "a"(v), "Nd"(port)); }
static inline uint8_t inb(uint16_t port) { uint8_t v; asm volatile("inb %1, %0" : "=a"(v) : "Nd"(port)); return v; }
static void serial_char(char c) {
    for (int i = 0; i < 10000 && !(inb(0x3F8 + 5) & 0x20); i++) {}
    outb(0x3F8, (uint8_t)c);
}
static void print(const CHAR16* s) { ST->ConOut->OutputString(ST->ConOut, s); }
static void print_ascii(const char* s) {                      // CHAR16 conversion for messages from elf_check.h
    CHAR16 buf[128]; int i = 0;
    while (s[i] && i < 127) { buf[i] = (CHAR16)(uint8_t)s[i]; i++; }
    buf[i] = 0; print(buf);
}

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

// Numbered start-up phases on screen and COM1: when a machine stops, the
// last "[EnoaBoot N/10]" line says where; "[EnoaOS] prevzato" is the kernel's
// first acknowledgement.
constexpr int PHASES = 8;
static void phase(int n, const CHAR16* msg) {             // printed when the phase starts
    ST->ConOut->SetAttribute(ST->ConOut, 0x0B);
    print(L"[EnoaBoot "); print_dec(n); print(L"/"); print_dec(PHASES); print(L"] ");
    ST->ConOut->SetAttribute(ST->ConOut, 0x07); print(msg); print(L"\r\n");
}
static void step(const CHAR16* msg) {                     // detail inside a phase
    print(L"      "); print(msg); print(L"\r\n");
}
// after ExitBootServices: serial only
static void serial_str(const char* s) { for (; *s; s++) serial_char(*s); }
static void serial_dec(uint64_t v) { char b[21]; int i = 20; b[i] = 0; do { b[--i] = (char)('0' + v % 10); v /= 10; } while (v); serial_str(b + i); }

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

// ------------------------------------------------------------------ ELF (validated in elf_check.h)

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
static EFI_FILE_PROTOCOL* open_root();

// \EnoaOS\boot.cfg (optional, ASCII):  resolution=1920x1080 | resolution=native
static uint32_t cfg_width, cfg_height; static bool cfg_native;
static void read_config() {
    EFI_FILE_PROTOCOL* root = open_root(); EFI_FILE_PROTOCOL* f;
    if (EFI_ERROR(root->Open(root, &f, L"\\EnoaOS\\boot.cfg", EFI_FILE_MODE_READ, 0))) { root->Close(root); return; }
    char text[512]; UINTN n = sizeof(text) - 1;
    if (EFI_ERROR(f->Read(f, &n, text))) n = 0;
    text[n] = 0;
    f->Close(f); root->Close(root);
    for (char* line = text; *line;) {
        char* end = line; while (*end && *end != '\n') end++;
        if (!memcmp(line, "resolution=", 11)) {
            const char* v = line + 11;
            if (!memcmp(v, "native", 6)) cfg_native = true;
            else {
                uint32_t w = 0, h = 0;
                while (*v >= '0' && *v <= '9') w = w * 10 + (uint32_t)(*v++ - '0');
                if (*v == 'x' || *v == 'X') { v++; while (*v >= '0' && *v <= '9') h = h * 10 + (uint32_t)(*v++ - '0'); }
                if (w >= 640 && h >= 480) { cfg_width = w; cfg_height = h; }
            }
        }
        line = *end ? end + 1 : end;
    }
}

static bool hypervisor() {
    uint32_t a, b, c, d;
    asm volatile("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(1), "c"(0));
    return c & (1u << 31);
}

static void setup_gop(BootInfo* bi) {
    EFI_GRAPHICS_OUTPUT_PROTOCOL* gop = nullptr;
    EFI_STATUS st = BS->LocateProtocol(&GOP_GUID, nullptr, (void**)&gop);
    if (EFI_ERROR(st) || !gop) fail(L"GOP neni k dispozici", st);

    // Virtual machines: the largest mode up to 1280x800 (fits every VM window).
    // Real PCs: the largest mode up to 1920x1200 with the aspect ratio of the
    // mode the firmware started in, which is normally the panel's native one.
    // \EnoaOS\boot.cfg can ask for an exact resolution or the native maximum.
    if(!gop->Mode||!gop->Mode->Info||gop->Mode->SizeOfInfo<sizeof(EFI_GRAPHICS_OUTPUT_MODE_INFORMATION))fail(L"GOP: neplatne informace o rezimu");
    auto* cur = gop->Mode->Info;
    uint32_t max_w = 1280, max_h = 800;
    bool real = !hypervisor();
    if (real || cfg_native) { max_w = 1920; max_h = 1200; }
    if (cfg_native) { max_w = 7680; max_h = 4320; }
    uint64_t aspect = cur->VerticalResolution ? (uint64_t)cur->HorizontalResolution * 1000 / cur->VerticalResolution : 0;
    uint32_t best = gop->Mode->Mode; uint64_t best_px = 0; bool exact = false;
    for (int pass = 0; pass < 2 && !best_px; pass++)
        for (uint32_t m = 0; m < gop->Mode->MaxMode; m++) {
            EFI_GRAPHICS_OUTPUT_MODE_INFORMATION* info=nullptr; UINTN sz=0;
            if (EFI_ERROR(gop->QueryMode(gop,m,&sz,&info))||!info)continue;
            bool valid=sz>=sizeof(*info)&&firmware::gop_geometry(info->HorizontalResolution,info->VerticalResolution,info->PixelsPerScanLine,info->PixelFormat);
            uint32_t w=valid?info->HorizontalResolution:0,h=valid?info->VerticalResolution:0;
            BS->FreePool(info);
            if(!valid)continue;
            if (cfg_width && w == cfg_width && h == cfg_height) { best = m; exact = true; best_px = 1; break; }
            if (w > max_w || h > max_h) continue;
            if (real && pass == 0 && aspect && (uint64_t)w * 1000 / h != aspect) continue;   // keep the panel's shape
            uint64_t px = (uint64_t)w * h;
            if (px > best_px) { best_px = px; best = m; }
        }
    (void)exact;
    if (best != gop->Mode->Mode && EFI_ERROR(gop->SetMode(gop, best))) gop->SetMode(gop, gop->Mode->Mode);
    if (!gop->Mode->FrameBufferBase) fail(L"graficka karta nema linearni framebuffer (GOP BltOnly)");

    if(!gop->Mode||!gop->Mode->Info||gop->Mode->SizeOfInfo<sizeof(EFI_GRAPHICS_OUTPUT_MODE_INFORMATION))
        fail(L"GOP: neplatny aktivni rezim");
    auto* info = gop->Mode->Info;
    if(!firmware::framebuffer(info->HorizontalResolution,info->VerticalResolution,info->PixelsPerScanLine,
                              info->PixelFormat,gop->Mode->FrameBufferBase,gop->Mode->FrameBufferSize))
        fail(L"GOP: neplatne rozmery nebo rozsah framebufferu");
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

// ------------------------------------------------------------------ verified boot
// Kernel and RAM disk carry Ed25519 signatures (FILE.sig) made with
// EnoaSoft's boot key; the public half is compiled into this loader, which
// UEFI Secure Boot itself verifies. With Secure Boot on, an unsigned or
// changed kernel/RAM disk is refused; with it off the loader only warns
// (anyone could replace the loader then). docs/SECURE_BOOT.md.
static bool read_exact(const CHAR16* path, void* buf, UINTN size);   // A/B section below
static const uint8_t BOOT_PUBLIC_KEY[32] = {
#include "boot_pubkey.inc"
};
static bool secure_boot;
// Anti-rollback: the lowest security version EnoaBoot still starts, kept in
// a UEFI variable that is non-volatile and boot-services-only, so the running
// OS cannot lower it. Raised when a confirmed (non-trial) system starts.
constexpr EFI_GUID ENOASOFT_GUID = {0x6e6f6145, 0x4f53, 0x4b42, {0x8e, 0x0d, 0x45, 0x6e, 0x6f, 0x61, 0x53, 0x66}};
constexpr uint32_t VAR_NV_BS = 3;                          // NON_VOLATILE | BOOTSERVICE_ACCESS (no runtime access)
static uint32_t min_svn, last_svn;
static uint32_t read_min_svn() {
    uint32_t v = 0; UINTN n = sizeof(v); uint32_t attr;
    if (EFI_ERROR(ST->RuntimeServices->GetVariable(L"EnoaOSMinSvn", &ENOASOFT_GUID, &attr, &n, &v)) || n != sizeof(v)) return 0;
    return v;
}

static bool secure_boot_enabled() {
    uint8_t v = 0; UINTN n = 1; uint32_t attr;
    return !EFI_ERROR(ST->RuntimeServices->GetVariable(L"SecureBoot", &GLOBAL_VAR_GUID, &attr, &n, &v)) && n == 1 && v == 1;
}

// nullptr when `data` is signed for `kind`, else the reason
static const char* check_signature(const CHAR16* sig_path, const char* kind, const void* data, UINTN size) {
    uint8_t blob[72];
    if (!read_exact(sig_path, blob, sizeof(blob))) return "chybi podpis (.sig)";
    if (blob[0] != 'E' || blob[1] != 'S' || blob[2] != 'G' || blob[3] != '2') return "neznamy format podpisu";
    uint32_t svn = blob[4] | blob[5] << 8 | blob[6] << 16 | (uint32_t)blob[7] << 24;
    const uint8_t* sig = blob + 8;
    uint8_t msg[15 + 8 + 4 + 64]; UINTN m = 0;
    const char* prefix = "EnoaOS boot v2";
    for (const char* p = prefix; *p; p++) msg[m++] = (uint8_t)*p;
    msg[m++] = 0;
    for (const char* p = kind; *p; p++) msg[m++] = (uint8_t)*p;
    msg[m++] = 0;
    for (int i = 0; i < 4; i++) msg[m++] = blob[4 + i];
    crypto::sha512(data, size, msg + m); m += 64;
    if (!crypto::ed25519_verify(sig, msg, m, BOOT_PUBLIC_KEY)) return "podpis nesouhlasi (soubor byl zmenen nebo podepsan jinym klicem)";
    last_svn = svn;
    if (svn < min_svn) return "starsi bezpecnostni verze nez uz bezel system (ochrana proti navratu)";
    return nullptr;
}

// Applies the policy: refusal with Secure Boot, a warning without it.
static const char* verify_or_warn(const CHAR16* sig_path, const char* kind, const void* data, UINTN size) {
    const char* why = check_signature(sig_path, kind, data, size);
    if (!why) { print(L"      podpis "); print_ascii(kind); print(L": overen (bezpecnostni verze "); print_dec(last_svn); print(L")\r\n"); return nullptr; }
    if (secure_boot) return why;
    ST->ConOut->SetAttribute(ST->ConOut, 0x0E);
    print(L"      VAROVANI: "); print_ascii(kind); print(L" - "); print_ascii(why); print(L" (Secure Boot vypnut, pokracuji)\r\n");
    ST->ConOut->SetAttribute(ST->ConOut, 0x07);
    return nullptr;
}

static const CHAR16* sig_path_for(uint8_t slot) {
    namespace bs2 = enoa::bootstate;
    return slot == bs2::SLOT_A ? L"\\EnoaOS\\slots\\a\\kernel.elf.sig" : slot == bs2::SLOT_B ? L"\\EnoaOS\\slots\\b\\kernel.elf.sig" : L"\\EnoaOS\\kernel.elf.sig";
}

// ------------------------------------------------------------------ A/B slots
namespace bs = enoa::bootstate;

static bool read_exact(const CHAR16* path, void* buf, UINTN size) {
    EFI_FILE_PROTOCOL* root = open_root(); EFI_FILE_PROTOCOL* f;
    bool ok = false;
    if (!EFI_ERROR(root->Open(root, &f, path, EFI_FILE_MODE_READ, 0))) {
        UINTN n = size;
        ok = !EFI_ERROR(f->Read(f, &n, buf)) && n == size;
        f->Close(f);
    }
    root->Close(root);
    return ok;
}
static bool write_exact(const CHAR16* path, const void* buf, UINTN size) {
    EFI_FILE_PROTOCOL* root = open_root(); EFI_FILE_PROTOCOL* f;
    bool ok = false;
    if (!EFI_ERROR(root->Open(root, &f, path, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, 0))) {
        UINTN n = size;
        f->SetPosition(f, 0);
        ok = !EFI_ERROR(f->Write(f, &n, buf)) && n == size && !EFI_ERROR(f->Flush(f));
        f->Close(f);
    }
    root->Close(root);
    return ok;
}

static const CHAR16* const STATE_PATH[2] = {L"\\EnoaOS\\bootstate.0", L"\\EnoaOS\\bootstate.1"};
static bs::State boot_state; static int state_copy = -1; static bool have_state;

static void print_slot(uint8_t slot) {
    if (slot == bs::LEGACY) { print(L"puvodni system"); return; }
    print(L"slot "); CHAR16 c[2] = {(CHAR16)bs::slot_letter(slot), 0}; print(c);
    const char* v = boot_state.version[slot - 1];
    if (v[0]) { print(L" (EnoaOS "); print_ascii(v); print(L")"); }
}

static void diagnostics() {
    print(L"\r\n  --- Diagnostika startu ---\r\n");
    for (int i = 0; i < 2; i++) {
        bs::State c{}; bool r = read_exact(STATE_PATH[i], &c, sizeof(c));
        print(L"  bootstate."); print_dec(i); print(L": ");
        if (!r) { print(L"chybi\r\n"); continue; }
        if (!bs::valid(c)) { print(L"POSKOZENY (ignoruje se)\r\n"); continue; }
        print(L"seq "); print_dec(c.seq); print(L", aktivni "); CHAR16 a[2] = {(CHAR16)bs::slot_letter(c.active), 0}; print(a);
        if (c.pending != bs::NONE) { print(L", ceka na potvrzeni "); CHAR16 p[2] = {(CHAR16)bs::slot_letter(c.pending), 0}; print(p); print(L" (pokusu "); print_dec(c.tries); print(L")"); }
        print(L"\r\n");
    }
    print(L"  slot a: "); print_ascii(boot_state.version[0][0] ? boot_state.version[0] : "-");
    print(L", slot b: "); print_ascii(boot_state.version[1][0] ? boot_state.version[1] : "-"); print(L"\r\n");
    print(L"  Secure Boot: "); print(secure_boot ? L"zapnut" : L"vypnut");
    print(L", nejnizsi povolena bezpecnostni verze kernelu: "); print_dec(min_svn); print(L"\r\n");
    print(L"  Zavadec vypisuje faze [EnoaBoot N/8]; kernel potvrdi start radkem [EnoaOS] prevzato.\r\n");
    print(L"  Libovolna klavesa = zpet do nabidky\r\n");
    EFI_INPUT_KEY k;
    while (EFI_ERROR(ST->ConIn->ReadKeyStroke(ST->ConIn, &k))) BS->Stall(20000);
}

static bool key_within(UINTN ms) {
    EFI_INPUT_KEY k;
    for (UINTN t = 0; t < ms; t += 20) { if (!EFI_ERROR(ST->ConIn->ReadKeyStroke(ST->ConIn, &k))) return true; BS->Stall(20000); }
    return false;
}

// Chooses the system to start. Writes the state back when a try is used up.
static uint8_t choose_slot(bool& trial) {
    trial = false;
    bs::State c[2]; bool r0 = read_exact(STATE_PATH[0], &c[0], sizeof(bs::State)), r1 = read_exact(STATE_PATH[1], &c[1], sizeof(bs::State));
    boot_state = bs::pick(r0 ? &c[0] : nullptr, r1 ? &c[1] : nullptr, state_copy);
    have_state = state_copy >= 0;
    if (!have_state) return bs::LEGACY;                    // no slots yet: the original layout
    bs::State before = boot_state;
    bs::Decision d = bs::decide(boot_state);
    uint8_t previous = d.slot == boot_state.active ? (boot_state.active == bs::SLOT_A || boot_state.active == bs::SLOT_B ?
                       (boot_state.version[bs::other(boot_state.active) - 1][0] ? bs::other(boot_state.active) : bs::LEGACY) : bs::NONE)
                       : boot_state.active;
    print(L"      start: "); print_slot(d.slot); if (d.trial) { print(L", zkusebni start (zbyva "); print_dec(boot_state.tries); print(L")"); }
    print(L"\r\n      [Mezernik] nabidka: predchozi system, diagnostika\r\n");
    if (key_within(1000)) {
        BS->Stall(300000);
        ST->ConIn->Reset(ST->ConIn, false);             // drop the keys that opened the menu
        for (;;) {
            print(L"\r\n  1  "); print_slot(d.slot); print(L"\r\n");
            if (previous != bs::NONE && previous != d.slot) { print(L"  2  predchozi: "); print_slot(previous); print(L"\r\n"); }
            print(L"  3  diagnostika\r\n  volba: ");
            EFI_INPUT_KEY k;
            for (;;) {                                  // only 1, 2, 3 or Enter choose; anything else is ignored
                while (EFI_ERROR(ST->ConIn->ReadKeyStroke(ST->ConIn, &k))) BS->Stall(20000);
                if (k.UnicodeChar == '1' || k.UnicodeChar == '2' || k.UnicodeChar == '3' || k.UnicodeChar == '\r') break;
            }
            print(L"\r\n");
            if (k.UnicodeChar == '3') { diagnostics(); continue; }
            if (k.UnicodeChar == '2' && previous != bs::NONE && previous != d.slot) {
                boot_state = before;                    // the update keeps its tries
                print(L"      start: "); print_slot(previous); print(L" (jen tentokrat)\r\n");
                return previous;
            }
            break;
        }
    }
    if (d.state_changed) {
        boot_state.seq = before.seq + 1;
        bs::seal(boot_state);
        int to = bs::next_copy(state_copy);
        if (!write_exact(STATE_PATH[to], &boot_state, sizeof(boot_state)))
            print(L"      (stav startu nelze zapsat - disk jen pro cteni?)\r\n");
        else state_copy = to;
    }
    trial = d.trial;
    return d.slot;
}

static const CHAR16* kernel_path(uint8_t slot) {
    return slot == bs::SLOT_A ? L"\\EnoaOS\\slots\\a\\kernel.elf" : slot == bs::SLOT_B ? L"\\EnoaOS\\slots\\b\\kernel.elf" : L"\\EnoaOS\\kernel.elf";
}

// Optional RAM disk (live / installer boot): read straight into kernel-owned pages.
static void capture_boot_partition(BootInfo* bi){
    memset(bi->_pad,0,sizeof bi->_pad);
    memset(bi->boot_partition_guid,0,sizeof bi->boot_partition_guid);
    EFI_LOADED_IMAGE_PROTOCOL* li=nullptr;
    EFI_DEVICE_PATH* dev=nullptr;
    if(EFI_ERROR(BS->HandleProtocol(IMAGE,&LOADED_IMAGE_GUID,(void**)&li))||!li)return;
    if(EFI_ERROR(BS->HandleProtocol(li->DeviceHandle,&DEVICE_PATH_GUID,(void**)&dev))||!dev)return;
    // Firmware owns this protocol. Bound the number and length of nodes.
    unsigned size=0;
    for(unsigned nodes=0;nodes<128;nodes++){
        if(size>4096-4)return;
        auto* d=(const EFI_DEVICE_PATH*)((const uint8_t*)dev+size);
        unsigned len=dp_len(d);
        if(len<4||len>4096-size)return;
        size+=len;
        if(dp_end(d)){
            if(boot_volume::gpt_guid((const uint8_t*)dev,size,bi->boot_partition_guid)){
                memcpy(bi->_pad,boot_volume::TAG,sizeof bi->_pad);
                print(L"      GPT boot partition identity captured\r\n");
            }
            return;
        }
    }
}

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
    if (const char* why = verify_or_warn(L"\\EnoaOS\\initrd.img.sig", "initrd", (const void*)phys, size)) {
        ST->ConOut->SetAttribute(ST->ConOut, 0x0C);
        print(L"\r\n[EnoaBoot] CHYBA: RAM disk odmitnut (Secure Boot): "); print_ascii(why); print(L"\r\n");
        for (;;) BS->Stall(1000000);
    }
    bi->initrd_phys = phys;
    bi->initrd_size = size;
    return true;
}

static void* read_file(const CHAR16* path, UINTN* out_size, bool required = true) {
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
    if (EFI_ERROR(st)) { if (!required) { root->Close(root); return nullptr; } fail(L"nelze otevrit soubor kernelu", st); }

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

// Installed systems: make sure the firmware has a "EnoaOS" boot entry pointing
// at this loader. Some PCs only boot internal disks through NVRAM entries and
// ignore the \EFI\BOOT\BOOTX64.EFI fallback. Skipped for USB sticks.
static void name_for(CHAR16* out, uint16_t n) {
    const CHAR16* hex = L"0123456789ABCDEF";
    const CHAR16* p = L"Boot";
    for (int i = 0; i < 4; i++) out[i] = p[i];
    for (int i = 0; i < 4; i++) out[4 + i] = hex[(n >> (12 - 4 * i)) & 0xF];
    out[8] = 0;
}

static bool is_enoaos_entry(const uint8_t* opt, UINTN size) {
    if (size < 6 + 14) return false;
    const CHAR16* want = L"EnoaOS";
    auto* desc = (const CHAR16*)(opt + 6);
    for (int i = 0; i < 7; i++) if (desc[i] != want[i]) return false;
    return true;
}

static void ensure_boot_entry() {
    auto* RT = ST->RuntimeServices;
    if (!RT || !RT->GetVariable || !RT->SetVariable) return;
    EFI_LOADED_IMAGE_PROTOCOL* li;
    EFI_DEVICE_PATH* dev;
    if (EFI_ERROR(BS->HandleProtocol(IMAGE, &LOADED_IMAGE_GUID, (void**)&li)) || !li->FilePath) return;
    if (EFI_ERROR(BS->HandleProtocol(li->DeviceHandle, &DEVICE_PATH_GUID, (void**)&dev)) || !dev) return;
    UINTN dev_len = 0;
    for (auto* d = (const EFI_DEVICE_PATH*)dev; !dp_end(d); d = dp_next(d)) {
        if (d->Type == 3 && d->SubType == 5) return;                    // USB: removable, leave NVRAM alone
        dev_len += dp_len(d);
    }
    UINTN file_len = 0;
    for (auto* d = (const EFI_DEVICE_PATH*)li->FilePath;; d = dp_next(d)) { file_len += dp_len(d); if (dp_end(d)) break; }

    uint8_t buf[1024];
    uint16_t order[128]; UINTN osize = sizeof(order); uint32_t attr;
    if (EFI_ERROR(RT->GetVariable(L"BootOrder", &GLOBAL_VAR_GUID, &attr, &osize, order))) osize = 0;
    for (UINTN i = 0; i < osize / 2; i++) {
        CHAR16 name[9]; name_for(name, order[i]);
        UINTN size = sizeof(buf);
        if (!EFI_ERROR(RT->GetVariable(name, &GLOBAL_VAR_GUID, &attr, &size, buf)) && is_enoaos_entry(buf, size)) return;
    }

    const CHAR16* desc = L"EnoaOS";
    UINTN desc_bytes = 7 * 2, path_len = dev_len + file_len;
    UINTN total = 6 + desc_bytes + path_len;
    if (total > sizeof(buf) || osize + 2 > sizeof(order)) return;
    *(uint32_t*)buf = 1;                                                // LOAD_OPTION_ACTIVE
    *(uint16_t*)(buf + 4) = (uint16_t)path_len;
    memcpy(buf + 6, desc, desc_bytes);
    memcpy(buf + 6 + desc_bytes, dev, dev_len);
    memcpy(buf + 6 + desc_bytes + dev_len, li->FilePath, file_len);

    uint16_t slot = 0xFFFF;
    for (uint16_t n = 0; n < 0x100 && slot == 0xFFFF; n++) {
        CHAR16 name[9]; name_for(name, n);
        uint8_t probe[8]; UINTN psize = sizeof(probe);
        if (RT->GetVariable(name, &GLOBAL_VAR_GUID, &attr, &psize, probe) == EFI_NOT_FOUND) slot = n;
    }
    if (slot == 0xFFFF) return;
    CHAR16 name[9]; name_for(name, slot);
    if (EFI_ERROR(RT->SetVariable(name, &GLOBAL_VAR_GUID, EFI_VARIABLE_NV_BS_RT, total, buf))) return;
    uint16_t new_order[129];
    new_order[0] = slot;
    for (UINTN i = 0; i < osize / 2; i++) new_order[i + 1] = order[i];
    if (EFI_ERROR(RT->SetVariable(L"BootOrder", &GLOBAL_VAR_GUID, EFI_VARIABLE_NV_BS_RT, osize + 2, new_order))) return;
    step(L"Zaznam EnoaOS pridan do UEFI");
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
    phase(1, L"Firmware UEFI predal rizeni zavadeci");
    secure_boot = secure_boot_enabled();
    min_svn = read_min_svn();
    print(secure_boot ? L"      Secure Boot: zapnut - kernel a RAM disk musi byt podepsane\r\n"
                      : L"      Secure Boot: vypnut\r\n");

    // Boot info lives in kernel-owned memory so it survives ExitBootServices.
    uint64_t bi_phys = alloc_pages(1);
    auto* bi = (BootInfo*)bi_phys;
    bi->magic = BOOTINFO_MAGIC;
    bi->hhdm_base = HHDM_BASE;
    const char name[] = "EnoaBoot 0.2";
    memcpy(bi->bootloader, name, sizeof(name));

    read_config();
    phase(2, L"Grafika (GOP)");
    setup_gop(bi);
    print(L"      "); print_dec(bi->fb.width); print(L"x"); print_dec(bi->fb.height); print(L"\r\n");
    bi->rsdp_phys = find_rsdp();

    // ---- kernel ----
    phase(3, L"Vyber systemu, nacitam a overuji kernel");
    bool trial = false;
    uint8_t slot = choose_slot(trial);
    UINTN ksize = 0; uint8_t* kfile = (uint8_t*)read_file(kernel_path(slot), &ksize, false);
    // Everything about the file is checked before memory is allocated or copied.
    elf::Image img;
    const char* bad = kfile ? elf::check(kfile, ksize, img) : "soubor kernelu chybi";
    if (!bad) bad = verify_or_warn(sig_path_for(slot), "kernel", kfile, ksize);
    if (bad && slot != bs::LEGACY && have_state) {           // an update that cannot start: the previous system can
        uint8_t back = boot_state.active != slot ? boot_state.active : bs::LEGACY;
        print(L"      "); print_slot(slot); print(L" nelze spustit: "); print_ascii(bad); print(L"\r\n      startuji "); print_slot(back); print(L"\r\n");
        slot = back; trial = false;
        kfile = (uint8_t*)read_file(kernel_path(slot), &ksize, false);
        bad = kfile ? elf::check(kfile, ksize, img) : "soubor kernelu chybi";
        if (!bad) bad = verify_or_warn(sig_path_for(slot), "kernel", kfile, ksize);
    }
    bi->slot = slot; bi->trial = trial ? 1 : 0;
    // A confirmed system that verified with a newer security version raises
    // the floor; a trial start never does (its fallback must stay bootable).
    if (!bad && !trial && secure_boot && last_svn > min_svn &&
        !EFI_ERROR(ST->RuntimeServices->SetVariable(L"EnoaOSMinSvn", &ENOASOFT_GUID, VAR_NV_BS, sizeof(last_svn), &last_svn))) {
        print(L"      ochrana proti navratu: nejnizsi bezpecnostni verze je ted "); print_dec(last_svn); print(L"\r\n");
        min_svn = last_svn;
    }
    if (const char* why = bad) {
        ST->ConOut->SetAttribute(ST->ConOut, 0x0C);
        print(L"\r\n[EnoaBoot] CHYBA: neplatny kernel: "); print_ascii(why); print(L"\r\n");
        print(L"           Kernel nebyl spusten. Obnovte \\EnoaOS\\kernel.elf (instalacni ISO, update rollback).\r\n");
        for (;;) BS->Stall(1000000);
    }
    uint64_t vmin = img.vmin, vmax = img.vmax;
    uint64_t kpages = (vmax - vmin) / 4096;
    uint64_t kphys  = alloc_pages(kpages);
    auto* eh = (const elf::Ehdr*)kfile;
    for (int i = 0; i < eh->e_phnum; i++) {
        auto* ph = (const elf::Phdr*)(kfile + eh->e_phoff + i * sizeof(elf::Phdr));
        if (ph->p_type != elf::PT_LOAD || !ph->p_memsz) continue;
        memcpy((void*)(kphys + ph->p_vaddr - vmin), kfile + ph->p_offset, ph->p_filesz);
    }
    uint64_t kentry = img.entry;
    bi->kernel_phys = kphys; bi->kernel_virt = vmin; bi->kernel_size = vmax - vmin;
    print(L"      "); print_dec((vmax - vmin) / 1024); print(L" KiB @ "); print_hex(vmin); print(L"\r\n");

    phase(4, L"RAM disk a zaznam ve firmwaru");
    capture_boot_partition(bi);
    if (load_initrd(bi)) {
        step(L"RAM disk nacten (live / instalace)");
        print(L"      "); print_dec(bi->initrd_size / 1024); print(L" KiB\r\n");
    } else { step(L"RAM disk neni (start z disku)"); ensure_boot_entry(); }

    // ---- stack (64 KiB) + memory map output buffer ----
    constexpr uint64_t STACK_PAGES = 16;
    uint64_t stack_phys = alloc_pages(STACK_PAGES);

    // ---- probe memory map for highest physical address ----
    phase(5, L"Mapa pameti");
    UINTN msize = 0, mkey, dsize; uint32_t dver;
    BS->GetMemoryMap(&msize, nullptr, &mkey, &dsize, &dver);
    msize += 32 * dsize;
    EFI_MEMORY_DESCRIPTOR* mmap;
    if (EFI_ERROR(BS->AllocatePool(EfiLoaderData, msize, (void**)&mmap))) fail(L"AllocatePool mmap");
    // Output buffer for the whole map: one MemRegion per descriptor the
    // buffer above can hold, so the conversion after ExitBootServices can
    // never drop entries. If the map outgrows msize, GetMemoryMap fails
    // loudly below instead.
    uint64_t map_cap = memmap::capacity(msize, dsize);
    uint64_t map_out = alloc_pages((map_cap * sizeof(MemRegion) + 4095) / 4096);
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
    phase(6, L"Strankovani pripraveno"); print(L"      HHDM pokryva "); print_dec(gibs); print(L" GiB\r\n");

    print(L"      mapa: rezerva "); print_dec(map_cap); print(L" oblasti\r\n");
    phase(7, L"Ukoncuji boot services a spoustim kernel");

    // ---- exit boot services (retry if the map changed) ----
    for (int tries = 0;; tries++) {
        tmp = msize;
        s = BS->GetMemoryMap(&tmp, mmap, &mkey, &dsize, &dver);
        if (s == EFI_BUFFER_TOO_SMALL) fail(L"mapa pameti prerostla rezervu zavadece", s);
        if (EFI_ERROR(s)) fail(L"GetMemoryMap", s);
        s = BS->ExitBootServices(IMAGE, mkey);
        if (!EFI_ERROR(s)) break;
        if (tries > 4) fail(L"ExitBootServices", s);
    }
    // No firmware services from here on.
    asm volatile("cli");

    // ---- convert + merge memory map ----
    auto* out = (MemRegion*)map_out;
    uint64_t n = memmap::convert((const uint8_t*)mmap, tmp, dsize, out, map_cap, convert_type);
    if (n == ~0ULL) {                                    // impossible by construction; never truncate silently
        serial_str("[EnoaBoot] CHYBA: mapa pameti se nevejde do rezervy, start zastaven\r\n");
        for (;;) asm volatile("hlt");
    }
    bi->mem_count = n;
    serial_str("[EnoaBoot 8/8] Boot services ukonceny, mapa "); serial_dec(n);
    serial_str(" oblasti (popisovacu "); serial_dec(tmp / dsize); serial_str("), predavam rizeni kernelu\r\n");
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
