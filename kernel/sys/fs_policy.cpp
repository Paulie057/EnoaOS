// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "fs_policy.h"
#include "../fs/vfs.h"
#include "../lib/string.h"
#include "../lib/print.h"
#include "../mm/heap.h"
#include "../sched/sched.h"

namespace fs_policy {
namespace {

constexpr int E_ACCES = -13;

struct Zone { const char* path; bool subtree; uint32_t scope; };
// Longest matching entry wins.
const Zone ZONES[] = {
    {"/efi",                    true,  BOOT},
    {"/enoaos",                 true,  BOOT},
    {"/bin",                    true,  SYSTEM},
    {"/lib",                    true,  SYSTEM},
    {"/apps",                   true,  SYSTEM},
    {"/program files",          true,  SYSTEM},
    {"/program files (x86)",    true,  SYSTEM},
    {"/programdata",            true,  SYSTEM},
    {"/system",                 true,  SYSTEM},
    {"/system/update",          true,  UPDATE},
    {"/system/backup",          true,  UPDATE},
    {"/etc",                    true,  SYSTEM},
    {"/etc/passwd",             true,  ACCOUNTS},
    {"/etc/hostname",           true,  SETTINGS},
    {"/etc/keymap",             true,  SETTINGS},
    {"/etc/wallpaper",          true,  SETTINGS},
    {"/etc/login-wallpaper",    false, SETTINGS},
    {"/etc/wallpaper.bmp",      false, SETTINGS},
    {"/etc/login-wallpaper.bmp",false, SETTINGS},
    {"/etc/setup.lang",         true,  SETTINGS},
    {"/etc/update-policy",      true,  SETTINGS},
    {"/etc/update-channel",     true,  SETTINGS},
    {"/etc/hosts",              true,  SETTINGS},
    {"/etc/license",            true,  LICENSE},
    {"/etc/license.time",       true,  LICENSE},
    {"/etc/activation",         true,  LICENSE},
    {"/etc/activation-server",  true,  LICENSE},
    {"/etc/machine-id",         true,  LICENSE},
    {"/etc/studio.domains",     true,  DOMAINS},
    {"/home",                   false, ACCOUNTS},
    {"/users",                  false, ACCOUNTS},
    {"/media",                  false, MOUNTS},
    {"/mnt",                    true,  MOUNTS},
};

char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

// path (normalized, lower case) is `zone` or inside it
bool within(const char* path, const char* zone, bool subtree) {
    size_t n = strlen(zone);
    for (size_t i = 0; i < n; i++) if (path[i] != zone[i]) return false;
    return path[n] == 0 || (subtree && path[n] == '/');
}

uint32_t scope_of(const char* raw) {
    char norm[vfs::PATH_MAX];
    if (!vfs::normalize("/", raw, norm, sizeof(norm))) return ALL;   // unparsable: treat as protected
    for (char* p = norm; *p; p++) *p = lower(*p);
    const Zone* best = nullptr; size_t best_len = 0;
    for (const auto& z : ZONES) {
        size_t n = strlen(z.path);
        if (n >= best_len && within(norm, z.path, z.subtree)) { best = &z; best_len = n; }
    }
    return best ? best->scope : 0;
}

uint32_t granted() {
    Thread* t = sched::current();
    return t ? t->fs_grant : ALL;          // before the scheduler exists: early boot
}

} // namespace

uint32_t required(const char* path) { return scope_of(path); }

int check(const char* path, Op) {
    uint32_t need = scope_of(path);
    if (!need || (granted() & need)) return 0;
    return E_ACCES;
}

Grant::Grant(uint32_t scopes) {
    Thread* t = sched::current();
    saved_ = t ? t->fs_grant : 0;
    if (t) t->fs_grant |= scopes;
}
Grant::~Grant() {
    Thread* t = sched::current();
    if (t) t->fs_grant = saved_;
}

// ------------------------------------------------------------------ project domains
namespace {

const char* const FILE_PATH = "/etc/studio.domains";

bool valid_domain(const char* d) {
    size_t n = strlen(d);
    if (n < 3 || n > 100) return false;
    int label = 0, dots = 0;
    for (size_t i = 0; i < n; i++) {
        char c = d[i];
        if (c == '.') {
            if (!label || d[i - 1] == '-') return false;
            label = 0; dots++; continue;
        }
        bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || (c == '-' && label);
        if (!ok || ++label > 63) return false;
    }
    return label && d[n - 1] != '-' && dots >= 1;
}

// host of a URL file such as /etc/update-channel ("https://host/...")
void host_of_file(const char* path, char* out, size_t size) {
    out[0] = 0;
    uint8_t* data; uint64_t len;
    if (!vfs::read_all(path, &data, &len)) return;
    const char* s = (const char*)data; uint64_t i = 0;
    for (; i + 2 < len; i++) if (s[i] == ':' && s[i + 1] == '/' && s[i + 2] == '/') { i += 3; break; }
    if (i + 2 >= len) i = 0;
    size_t o = 0;
    while (i < len && o + 1 < size && s[i] != '/' && s[i] != ':' && s[i] != '\n' && s[i] != '\r' && s[i] != ' ') out[o++] = lower(s[i++]);
    out[o] = 0;
    kfree(data);
}

bool same_or_sub(const char* name, const char* base) {      // name == base or *.base
    size_t n = strlen(name), b = strlen(base);
    if (!b || n < b) return false;
    if (strcmp(name + n - b, base)) return false;
    return n == b || name[n - b - 1] == '.';
}

// Names a project must not take over: the system's own services and
// localhost. Pages served under them would look like EnoaSoft's.
bool reserved(const char* name) {
    static const char* const FIXED[] = {"localhost", "enoasoft.cz", "enoasoft.com", "github.com", "githubusercontent.com"};
    for (const char* f : FIXED) if (same_or_sub(name, f)) return true;
    char host[100];
    host_of_file("/etc/update-channel", host, sizeof(host));
    if (host[0] && same_or_sub(name, host)) return true;
    host_of_file("/etc/activation-server", host, sizeof(host));
    if (host[0] && same_or_sub(name, host)) return true;
    return false;
}

struct List { char names[MAX_DOMAINS][101]; int count; };

void load(List& l) {
    l.count = 0;
    uint8_t* data; uint64_t len;
    if (!vfs::read_all(FILE_PATH, &data, &len)) return;
    uint64_t i = 0;
    while (i < len && l.count < MAX_DOMAINS) {
        char line[128]; size_t o = 0;
        while (i < len && data[i] != '\n') { if (o + 1 < sizeof(line) && data[i] != '\r' && data[i] != ' ' && data[i] != '\t') line[o++] = lower((char)data[i]); i++; }
        i++;
        line[o] = 0;
        if (o && o <= 100 && line[0] != '#') memcpy(l.names[l.count++], line, o + 1);
    }
    kfree(data);
}

int save(const List& l) {
    char* buf = (char*)kmalloc(MAX_DOMAINS * 102 + 128);
    if (!buf) return vfs::E_IO;
    int n = ksnprintf(buf, 128, "# Enoa Studio project domains (resolve to 127.0.0.1); managed by the system\n");
    for (int i = 0; i < l.count; i++) n += ksnprintf(buf + n, 102, "%s\n", l.names[i]);
    Grant g(DOMAINS | SYSTEM);
    vfs::mkdir("/etc");
    int e = vfs::write_all(FILE_PATH, buf, (uint64_t)n);
    kfree(buf);
    return e;
}

} // namespace

int domain_add(const char* raw) {
    char name[101]; size_t n = 0;
    for (; raw[n] && n < 100; n++) name[n] = lower(raw[n]);
    if (raw[n]) return vfs::E_INVAL;
    name[n] = 0;
    if (!valid_domain(name)) return vfs::E_INVAL;
    if (reserved(name)) return E_ACCES;
    auto* l = new List;
    if (!l) return vfs::E_IO;
    load(*l);
    for (int i = 0; i < l->count; i++) if (!strcmp(l->names[i], name)) { delete l; return 0; }
    if (l->count == MAX_DOMAINS) { delete l; return vfs::E_NOSPC; }
    memcpy(l->names[l->count++], name, n + 1);
    int e = save(*l);
    delete l;
    return e;
}

int domain_remove(const char* raw) {
    char name[101]; size_t n = 0;
    for (; raw[n] && n < 100; n++) name[n] = lower(raw[n]);
    name[n] = 0;
    auto* l = new List;
    if (!l) return vfs::E_IO;
    load(*l);
    int found = -1;
    for (int i = 0; i < l->count; i++) if (!strcmp(l->names[i], name)) found = i;
    if (found < 0) { delete l; return vfs::E_NOENT; }
    for (int i = found; i + 1 < l->count; i++) memcpy(l->names[i], l->names[i + 1], sizeof(l->names[0]));
    l->count--;
    int e = save(*l);
    delete l;
    return e;
}

}
