// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "updater.h"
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

int apply(const char* path, bool force, const char** why) {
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

    // ---- backup of everything the package touches
    char bdir[64]; ksnprintf(bdir, sizeof(bdir), "%s/%s", BACKUP_ROOT, installed);
    installer::mkdir_p(bdir);
    char* manifest = (char*)kmalloc(L.h->file_count * 120 + 16);
    int mlen = 0;
    for (uint32_t i = 0; i < L.h->file_count; i++) {
        const char* p = L.entries[i].path;
        uint8_t* old; uint64_t old_size;
        if (vfs::read_all(p, &old, &old_size)) {
            char bp[vfs::PATH_MAX]; ksnprintf(bp, sizeof(bp), "%s%s", bdir, p);
            e = write_file_p(bp, old, old_size);
            kfree(old);
            if (e) { kfree(manifest); *why = "zaloha selhala (malo mista?)"; return e; }
            mlen += ksnprintf(manifest + mlen, 120, "R %s\n", p);
        } else {
            mlen += ksnprintf(manifest + mlen, 120, "A %s\n", p);
        }
    }
    char mp[96]; ksnprintf(mp, sizeof(mp), "%s/manifest", bdir);
    e = vfs::write_all(mp, manifest, mlen);
    kfree(manifest);
    if (e) { *why = "zaloha selhala"; return e; }

    // ---- install
    const uint8_t* data = L.files;
    for (uint32_t i = 0; i < L.h->file_count; i++) {
        e = write_file_p(L.entries[i].path, data, L.entries[i].size);
        if (e) { *why = "zapis selhal - pouzij update rollback"; return e; }
        data += L.entries[i].size;
    }
    char lp[64]; ksnprintf(lp, sizeof(lp), "%s/last", BACKUP_ROOT);
    vfs::write_all(lp, installed, strlen(installed));
    return sys_info::write_os_release("/", newv);
}

int rollback(char* restored, int size, const char** why) {
    fs_policy::Grant grant_(fs_policy::BOOT | fs_policy::SYSTEM | fs_policy::UPDATE);   // maintenance scope for this operation only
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
