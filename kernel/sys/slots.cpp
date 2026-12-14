// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "slots.h"
#include "update_report.h"
#include "fs_policy.h"
#include "../fs/vfs.h"
#include "../lib/print.h"
#include "../lib/string.h"
#include "../mm/heap.h"
#include "../arch/x86_64/cpu.h"
#include "../drivers/serial.h"

namespace bs = enoa::bootstate;

namespace slots {
namespace {

uint8_t running_slot = bs::LEGACY;
bool    is_trial;
const char* const STATE[2] = {"/EnoaOS/bootstate.0", "/EnoaOS/bootstate.1"};

bool files_equal(const char* a, const char* b) {
    uint8_t *x, *y; uint64_t nx, ny;
    if (!vfs::read_all(a, &x, &nx)) return false;
    if (!vfs::read_all(b, &y, &ny)) { kfree(x); return false; }
    bool eq = nx == ny && !memcmp(x, y, nx);
    kfree(x); kfree(y);
    return eq;
}

} // namespace

const char* dir(uint8_t slot) { return slot == bs::SLOT_A ? "/EnoaOS/slots/a" : slot == bs::SLOT_B ? "/EnoaOS/slots/b" : ""; }
uint8_t running() { return running_slot; }
bool trial() { return is_trial; }

void init(const enoa::BootInfo* bi) {
    running_slot = bi->slot <= bs::SLOT_B ? bi->slot : bs::LEGACY;
    is_trial = bi->trial && running_slot != bs::LEGACY;
    if (running_slot == bs::LEGACY) return;
    char to[64];
    const char* d = dir(running_slot);
    ksnprintf(to, sizeof(to), "%s/bin", d);         vfs::set_alias("/bin", to);
    ksnprintf(to, sizeof(to), "%s/system", d);      vfs::set_alias("/system", to);
    vfs::set_alias("/system/update", nullptr);      // shared state, outside the slots
    vfs::set_alias("/system/backup", nullptr);
    ksnprintf(to, sizeof(to), "%s/os-release", d);  vfs::set_alias("/etc/os-release", to);
    ksnprintf(to, sizeof(to), "%s/readme.txt", d);  vfs::set_alias("/readme.txt", to);
    char line[96];
    ksnprintf(line, sizeof(line), "[EnoaOS] system ze slotu %c%s\r\n", bs::slot_letter(running_slot), is_trial ? " (zkusebni start)" : "");
    serial::write(line);
}

bool read_state(bs::State& s, int& which) {
    bs::State c[2]; bool r[2];
    for (int i = 0; i < 2; i++) {
        uint8_t* d; uint64_t n;
        r[i] = vfs::read_all(STATE[i], &d, &n);
        if (r[i]) { r[i] = n >= sizeof(bs::State); if (r[i]) memcpy(&c[i], d, sizeof(bs::State)); kfree(d); }
    }
    s = bs::pick(r[0] ? &c[0] : nullptr, r[1] ? &c[1] : nullptr, which);
    return which >= 0;
}

int write_state(bs::State& s, int& which) {
    fs_policy::Grant grant(fs_policy::BOOT);
    bs::State cur; int w;
    uint32_t seq = read_state(cur, w) ? cur.seq : 0;
    s.seq = seq + 1;
    bs::seal(s);
    int to = bs::next_copy(w);
    int e = vfs::write_all(STATE[to], &s, sizeof(s));
    if (!e) which = to;
    return e;
}

void fault(const char* point, int value) {
#ifdef ENOA_DEV_UPDATE_KEY
    uint8_t* d; uint64_t n;
    if (!vfs::read_all("/EnoaOS/update-fault", &d, &n)) return;
    char text[64]; uint64_t k = n < 63 ? n : 63; memcpy(text, d, k); text[k] = 0; kfree(d);
    for (uint64_t i = 0; i < k; i++) if (text[i] == '\n' || text[i] == '\r') text[i] = 0;
    size_t pl = strlen(point);
    if (strncmp(text, point, pl)) return;
    if (text[pl] == ' ' && value >= 0) {           // "after-files N": only at that count
        int want = 0; for (const char* p = text + pl + 1; *p >= '0' && *p <= '9'; p++) want = want * 10 + (*p - '0');
        if (want != value) return;
    } else if (text[pl] != 0) return;
    char line[96]; ksnprintf(line, sizeof(line), "[EnoaOS] TEST: simulovany vypadek proudu (%s)\r\n", text);
    serial::write(line);
    cpu::halt_forever();
#else
    (void)point; (void)value;
#endif
}

void confirm_if_trial() {
    if (!is_trial) return;
    fault("no-confirm");
    bs::State s; int which;
    if (!read_state(s, which) || s.pending != running_slot) { is_trial = false; return; }
    fault("before-confirm");
    char previous[16] = "", now[16];
    if (s.active == bs::SLOT_A || s.active == bs::SLOT_B) { memcpy(previous, s.version[s.active - 1], 15); previous[15] = 0; }
    { memcpy(now, s.version[running_slot - 1], 15); now[15] = 0; }
    s.active = running_slot;
    s.pending = bs::NONE;
    s.tries = 0;
    if (write_state(s, which)) { kprintf("  [aktualizace] potvrzeni startu se nepodarilo zapsat\n"); return; }
    is_trial = false;
    update_report::installed(now, previous);
    char line[96]; ksnprintf(line, sizeof(line), "[EnoaOS] start potvrzen: slot %c je aktivni system\r\n", bs::slot_letter(running_slot));
    serial::write(line);
    // The firmware starts \EFI\BOOT\BOOTX64.EFI from the shared ESP; a new
    // loader from the package is installed only now, after a good start.
    char loader[80]; ksnprintf(loader, sizeof(loader), "%s/loader/BOOTX64.EFI", dir(running_slot));
    vfs::Inode n;
    if (vfs::lookup(loader, n) && !files_equal(loader, "/EFI/BOOT/BOOTX64.EFI")) {
        fs_policy::Grant grant(fs_policy::BOOT);
        uint8_t* d; uint64_t len;
        if (vfs::read_all(loader, &d, &len)) {
            uint8_t* old; uint64_t old_len;
            if (vfs::read_all("/EFI/BOOT/BOOTX64.EFI", &old, &old_len)) {
                vfs::mkdir("/EFI/EnoaOS");
                vfs::write_all("/EFI/EnoaOS/BOOTX64-prev.EFI", old, old_len);
                kfree(old);
            }
            vfs::write_all("/EFI/BOOT/BOOTX64.EFI", d, len);
            kfree(d);
        }
    }
}

bool print_status() {
    bs::State s; int which;
    bool have = read_state(s, which);
    kprintf("  bezi                : %s%c%s\n", running_slot == bs::LEGACY ? "puvodni rozlozeni (" : "slot ",
            running_slot == bs::LEGACY ? 'L' : bs::slot_letter(running_slot), running_slot == bs::LEGACY ? ")" : (is_trial ? " - zkusebni start" : ""));
    if (!have) { kprintf("  sloty A/B           : zatim nepouzite (prvni aktualizace je zalozi)\n"); return false; }
    kprintf("  slot a / slot b     : %s / %s\n", s.version[0][0] ? s.version[0] : "-", s.version[1][0] ? s.version[1] : "-");
    kprintf("  aktivni             : %c", bs::slot_letter(s.active));
    if (s.pending != bs::NONE) kprintf(", ceka na start: %c (pokusu %u)", bs::slot_letter(s.pending), s.tries);
    kprintf("\n");
    uint8_t prev = s.pending != bs::NONE ? s.active
                 : running_slot == bs::LEGACY ? bs::NONE
                 : (s.version[bs::other(running_slot) - 1][0] ? bs::other(running_slot) : bs::LEGACY);
    if (prev != bs::NONE && prev != running_slot)
        kprintf("  navrat              : %s%s   (update rollback)\n", prev == bs::LEGACY ? "puvodni system" : "slot ",
                prev == bs::LEGACY ? "" : (prev == bs::SLOT_A ? "a" : "b"));
    return true;
}

}
