// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "updater.h"
#include "slots.h"
#include "../lib/crypto.h"
#include "fs_policy.h"
#include "installer.h"
#include "license.h"
#include "system.h"
#include "../fs/vfs.h"
#include "../lib/ed25519.h"
#include "../lib/print.h"
#include "../lib/string.h"
#include "../mm/heap.h"

namespace {

const char* strstr_(const char* h, const char* n) {
    size_t k = strlen(n);
    for (; *h; h++) if (!strncmp(h, n, k)) return h;
    return nullptr;
}
const void* memchr_(const void* p, int c, size_t n) {
    auto* b = (const uint8_t*)p;
    for (size_t i = 0; i < n; i++) if (b[i] == (uint8_t)c) return b + i;
    return nullptr;
}

struct [[gnu::packed]] Header {
    char     magic[8];          // "ENUPD001"
    uint32_t format;            // 1
    uint32_t file_count;
    char     version[16];
    char     min_version[16];
    uint64_t payload_size;      // entries + data
    uint8_t  reserved[72];
};
struct [[gnu::packed]] Entry {
    char     path[112];
    uint64_t size;
    uint32_t flags;
    uint32_t pad;
};
static_assert(sizeof(Header) == 128 && sizeof(Entry) == 128, "update format");

constexpr uint64_t MAX_PACKAGE = 32ULL << 20;
constexpr const char* DOMAIN = "ENOA-UPDATE-v1";
constexpr const char* BACKUP_ROOT = "/system/backup";

// only system locations may be written by an update
bool path_allowed(const char* p) {
    if (p[0] != '/' || strstr_(p, "..") || strstr_(p, "//")) return false;
    if (!strncmp(p, "/system/backup", 14)) return false;
    static const char* const ok[] = {"/EFI/", "/EnoaOS/", "/bin/", "/system/", nullptr};
    for (int i = 0; ok[i]; i++) if (!strncmp(p, ok[i], strlen(ok[i]))) return true;
    return !strcmp(p, "/readme.txt");
}

struct Loaded {
    uint8_t* data = nullptr;
    uint64_t size = 0;
    const Header* h = nullptr;
    const Entry* entries = nullptr;
    const uint8_t* files = nullptr;
    ~Loaded() { kfree(data); }
};

// Update packages are verified with their own Ed25519 key, never the license
// key (see docs/UPDATES.md, "Signing keys").
const uint8_t UPDATE_PUBLIC_KEY[32] = {
#include "update_pubkey.inc"
};
const uint8_t* update_key() { return UPDATE_PUBLIC_KEY; }

int load(const char* path, Loaded& L, const char** why) {
    vfs::Inode n;
    if (!vfs::lookup(path, n) || n.dir) { *why = "soubor nenalezen"; return vfs::E_NOENT; }
    if (n.size > MAX_PACKAGE || n.size < sizeof(Header) + 64) { *why = "neplatna velikost balicku"; return vfs::E_INVAL; }
    if (!vfs::read_all(path, &L.data, &L.size)) { *why = "chyba cteni"; return vfs::E_IO; }
    L.h = (const Header*)L.data;
    if (memcmp(L.h->magic, "ENUPD001", 8) || L.h->format != 1) { *why = "neni to balicek EnoaOS (.enu)"; return vfs::E_INVAL; }
    uint64_t body = L.size - 64;
    if (sizeof(Header) + L.h->payload_size != body || L.h->file_count > 4096 ||
        (uint64_t)L.h->file_count * sizeof(Entry) > L.h->payload_size) { *why = "poskozena struktura"; return vfs::E_INVAL; }

    uint8_t digest[64];
    crypto::sha512(L.data, body, digest);
    uint8_t msg[14 + 64];
    memcpy(msg, DOMAIN, 14);
    memcpy(msg + 14, digest, 64);
    if (!crypto::ed25519_verify(L.data + body, msg, sizeof(msg), update_key())) {
        *why = "neplatny podpis - balicek nevydal EnoaSoft nebo byl zmenen";
        return vfs::E_INVAL;
    }
    L.entries = (const Entry*)(L.data + sizeof(Header));
    L.files = (const uint8_t*)(L.entries + L.h->file_count);
    uint64_t total = 0;
    for (uint32_t i = 0; i < L.h->file_count; i++) {
        const Entry& e = L.entries[i];
        if (memchr_(e.path, 0, sizeof(e.path)) == nullptr || !path_allowed(e.path)) { *why = "zakazana cesta v balicku"; return vfs::E_INVAL; }
        total += e.size;
    }
    if (sizeof(Header) + L.h->file_count * sizeof(Entry) + total != body) { *why = "nesedi velikost dat"; return vfs::E_INVAL; }
    return vfs::OK;
}

void parent_dir(const char* path, char* out, size_t size) {
    size_t n = strlen(path);
    while (n > 0 && path[n - 1] != '/') n--;
    if (n > 1) n--;
    if (n >= size) n = size - 1;
    memcpy(out, path, n); out[n] = 0;
}

int write_file_p(const char* path, const void* data, uint64_t size) {
    char dir[vfs::PATH_MAX];
    parent_dir(path, dir, sizeof(dir));
    installer::mkdir_p(dir);
    return vfs::write_all(path, data, size);
}

} // namespace

namespace updater {

bool dev_key() {
#ifdef ENOA_DEV_UPDATE_KEY
    return true;
#else
    return false;
#endif
}

const uint8_t* signing_key() { return UPDATE_PUBLIC_KEY; }

int verify(const char* path, Manifest* m, const char** why) {
    Loaded L;
    int e = load(path, L, why);
    if (e) return e;
    memset(m, 0, sizeof(*m));
    memcpy(m->version, L.h->version, 15);
    memcpy(m->min_version, L.h->min_version, 15);
    m->files = L.h->file_count;
    m->payload = L.h->payload_size;
    return vfs::OK;
}

int last_backup(char* version, int size) {
    uint8_t* d; uint64_t n;
    char p[64]; ksnprintf(p, sizeof(p), "%s/last", BACKUP_ROOT);
    if (!vfs::read_all(p, &d, &n)) return vfs::E_NOENT;
    int k = 0;
    while ((uint64_t)k < n && k < size - 1 && d[k] > ' ') { version[k] = (char)d[k]; k++; }
    version[k] = 0;
    kfree(d);
    return k ? vfs::OK : vfs::E_NOENT;
}

// Package path -> place inside a slot ("/EnoaOS/kernel.elf" -> "<slot>/kernel.elf",
// "/EFI/BOOT/BOOTX64.EFI" -> "<slot>/loader/BOOTX64.EFI", "/bin/x" -> "<slot>/bin/x").
void slot_path(const char* slot_dir, const char* p, char* out, size_t size) {
    if (!strncmp(p, "/EnoaOS/", 8)) ksnprintf(out, size, "%s/%s", slot_dir, p + 8);
    else if (!strncmp(p, "/EFI/", 5)) {
        const char* base = p; for (const char* q = p; *q; q++) if (*q == '/') base = q + 1;
        ksnprintf(out, size, "%s/loader/%s", slot_dir, base);
    } else ksnprintf(out, size, "%s%s", slot_dir, p);
}

// The update goes to the slot that is not running. The boot state never
// points at a slot while it is being written: first the target is marked
// empty, then filled and verified, and only then offered to EnoaBoot as
// `pending`. A power loss at any moment leaves the running system intact.
int apply(const char* path, bool force, const char** why) {
    namespace bs = enoa::bootstate;
    fs_policy::Grant grant_(fs_policy::BOOT | fs_policy::SYSTEM | fs_policy::UPDATE);   // maintenance scope for this operation only
    Loaded L;
    int e = load(path, L, why);
    if (e) return e;
    char installed[16] = "0.0.0";
    sys_info::installed_version("/", installed, sizeof(installed));
    char newv[16] = {}; memcpy(newv, L.h->version, 15);
    char minv[16] = {}; memcpy(minv, L.h->min_version, 15);
    if (!force && sys_info::compare_versions(newv, installed) <= 0) { *why = "balicek neni novejsi nez nainstalovana verze (--force)"; return vfs::E_INVAL; }
    if (minv[0] && sys_info::compare_versions(installed, minv) < 0) { *why = "nainstalovana verze je prilis stara, nejdriv nainstaluj starsi aktualizaci"; return vfs::E_INVAL; }

    bs::State st; int which;
    slots::read_state(st, which);                 // no state yet: legacy system active
    if (st.pending != bs::NONE) { *why = "predchozi aktualizace ceka na spusteni - nejdriv restartuj"; return vfs::E_INVAL; }
    uint8_t run = slots::running();
    uint8_t target = bs::other(run);
    const char* tdir = slots::dir(target);

    // 1. the target slot is about to change: nothing may start it
    st.version[target - 1][0] = 0;
    if (st.active == target) st.active = run;
    st.once = bs::NONE;
    if ((e = slots::write_state(st, which))) { *why = "stav startu nelze zapsat"; return e; }
    slots::fault("before-files");

    // 2. a clean copy of the package in the target slot
    vfs::remove_tree(tdir);
    if ((e = installer::mkdir_p(tdir))) { *why = "slot nelze zalozit"; return e; }
    const uint8_t* data = L.files;
    char dest[vfs::PATH_MAX];
    for (uint32_t i = 0; i < L.h->file_count; i++) {
        slot_path(tdir, L.entries[i].path, dest, sizeof(dest));
        if ((e = write_file_p(dest, data, L.entries[i].size))) { *why = "zapis do slotu selhal (malo mista?) - bezici system zustava"; return e; }
        data += L.entries[i].size;
        slots::fault("after-files", (int)i + 1);
    }
    char rel[96]; ksnprintf(rel, sizeof(rel), "%s", tdir);
    if ((e = sys_info::write_os_release(rel, newv))) { *why = "zapis verze do slotu selhal"; return e; }
    // write_os_release(root) writes <root>/etc/os-release; the slot keeps it at <slot>/os-release
    {
        char from[vfs::PATH_MAX], to[vfs::PATH_MAX];
        ksnprintf(from, sizeof(from), "%s/etc/os-release", tdir); ksnprintf(to, sizeof(to), "%s/os-release", tdir);
        uint8_t* d; uint64_t n;
        if (vfs::read_all(from, &d, &n)) { e = vfs::write_all(to, d, n); kfree(d); if (e) { *why = "zapis verze do slotu selhal"; return e; } }
    }

    // 3. read everything back and compare with the signed package
    slots::fault("before-verify");
    data = L.files;
    for (uint32_t i = 0; i < L.h->file_count; i++) {
        slot_path(tdir, L.entries[i].path, dest, sizeof(dest));
        uint8_t* back; uint64_t n;
        uint8_t want[32], got[32];
        crypto::sha256(data, L.entries[i].size, want);
        bool ok = vfs::read_all(dest, &back, &n) && n == L.entries[i].size;
        if (ok) { crypto::sha256(back, n, got); kfree(back); ok = !memcmp(want, got, 32); }
        if (!ok) { *why = "kontrola zapsaneho slotu selhala - bezici system zustava"; return vfs::E_IO; }
        data += L.entries[i].size;
    }

    // 4. offer it to EnoaBoot: tried at most TRIES times until a start is confirmed
    memcpy(st.version[target - 1], newv, 15); st.version[target - 1][15] = 0;
    st.pending = target;
    st.tries = bs::TRIES;
    if ((e = slots::write_state(st, which))) { *why = "stav startu nelze zapsat"; return e; }
    slots::fault("after-state");
    return vfs::OK;
}

int rollback(char* restored, int size, const char** why) {
    fs_policy::Grant grant_(fs_policy::BOOT | fs_policy::SYSTEM | fs_policy::UPDATE);   // maintenance scope for this operation only
    {   // A/B: start the previous system again (the files of both stay)
        namespace bs = enoa::bootstate;
        bs::State st; int which;
        if (slots::read_state(st, which)) {
            uint8_t run = slots::running();
            uint8_t prev = st.pending != bs::NONE ? st.active                 // update not started yet: drop it
                         : run == bs::LEGACY ? bs::NONE
                         : (st.version[bs::other(run) - 1][0] ? bs::other(run) : bs::LEGACY);
            if (prev == bs::NONE || (prev == run && st.pending == bs::NONE)) { *why = "neni predchozi system"; return vfs::E_NOENT; }
            if (st.pending != bs::NONE) { st.version[st.pending - 1][0] = 0; st.pending = bs::NONE; }
            st.active = prev; st.once = bs::NONE;
            int e = slots::write_state(st, which);
            if (e) { *why = "stav startu nelze zapsat"; return e; }
            const char* v = prev == bs::LEGACY ? "puvodni" : st.version[prev - 1];
            int k = 0; while (v[k] && k < size - 1) { restored[k] = v[k]; k++; } restored[k] = 0;
            return vfs::OK;
        }
    }
    char ver[16];
    if (last_backup(ver, sizeof(ver))) { *why = "zadna zaloha"; return vfs::E_NOENT; }
    char bdir[64]; ksnprintf(bdir, sizeof(bdir), "%s/%s", BACKUP_ROOT, ver);
    char mp[96]; ksnprintf(mp, sizeof(mp), "%s/manifest", bdir);
    uint8_t* d; uint64_t n;
    if (!vfs::read_all(mp, &d, &n)) { *why = "chybi manifest zalohy"; return vfs::E_IO; }
    char* text = (char*)kmalloc(n + 1); memcpy(text, d, n); text[n] = 0; kfree(d);
    int e = vfs::OK;
    for (char* line = text; *line && !e;) {
        char* end = line; while (*end && *end != '\n') end++;
        char saved = *end; *end = 0;
        if (line[0] && line[1] == ' ') {
            const char* p = line + 2;
            if (line[0] == 'A') vfs::unlink(p);
            else if (line[0] == 'R') {
                char bp[vfs::PATH_MAX]; ksnprintf(bp, sizeof(bp), "%s%s", bdir, p);
                uint8_t* f; uint64_t fs;
                if (vfs::read_all(bp, &f, &fs)) { e = write_file_p(p, f, fs); kfree(f); }
                else e = vfs::E_IO;
            }
        }
        *end = saved;
        line = *end ? end + 1 : end;
    }
    kfree(text);
    if (e) { *why = "obnova souboru selhala"; return e; }
    char lp[64]; ksnprintf(lp, sizeof(lp), "%s/last", BACKUP_ROOT);
    vfs::unlink(lp);
    int k = 0; while (ver[k] && k < size - 1) { restored[k] = ver[k]; k++; } restored[k] = 0;
    return sys_info::write_os_release("/", ver);
}

}
