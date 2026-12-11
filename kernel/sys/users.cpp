// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "users.h"
#include "../../common/profile.h"
#include "fs_policy.h"
#include "../fs/vfs.h"
#include "../lib/crypto.h"
#include "../lib/print.h"
#include "../lib/string.h"
#include "../mm/heap.h"

namespace {

constexpr const char* PASSWD = "/etc/passwd";
constexpr int MAX_USERS = 32;
constexpr int ROUNDS = 10000;

struct Record {
    char name[users::NAME_MAX + 1];
    char salt[33];
    char hash[65];
    bool admin;
    char home[64];
};

Record recs[MAX_USERS];
int    nrecs;
users::User session;
bool   logged_in;
char   host[32] = "enoaos";

void hash_password(const char* salt_hex, const char* pw, char out_hex[65]) {
    uint8_t h[32];
    crypto::Sha256 s0; s0.update(salt_hex, strlen(salt_hex)); s0.update(pw, strlen(pw)); s0.final(h);
    for (int i = 1; i < ROUNDS; i++) {
        crypto::Sha256 s;
        s.update(h, 32); s.update(salt_hex, strlen(salt_hex)); s.update(pw, strlen(pw));
        s.final(h);
    }
    crypto::to_hex(h, 32, out_hex);
}

// split a line into up to n fields by ':'
int fields(char* line, char** out, int n) {
    int k = 0;
    out[k++] = line;
    for (char* p = line; *p && k < n; p++) if (*p == ':') { *p = 0; out[k++] = p + 1; }
    return k;
}

void copy(char* dst, const char* src, size_t size) {
    size_t n = strlen(src); if (n > size - 1) n = size - 1;
    memcpy(dst, src, n); dst[n] = 0;
}

void load() {
    nrecs = 0;
    uint8_t* data; uint64_t size;
    if (!vfs::read_all(PASSWD, &data, &size)) return;
    char* text = (char*)kmalloc(size + 1);
    memcpy(text, data, size); text[size] = 0;
    kfree(data);
    char* line = text;
    while (*line && nrecs < MAX_USERS) {
        char* end = line;
        while (*end && *end != '\n') end++;
        bool last = !*end;
        *end = 0;
        char* f[5];
        if (fields(line, f, 5) == 5 && users::valid_name(f[0])) {
            Record& r = recs[nrecs++];
            copy(r.name, f[0], sizeof(r.name));
            copy(r.salt, f[1], sizeof(r.salt));
            copy(r.hash, f[2], sizeof(r.hash));
            r.admin = !strcmp(f[3], "admin");
            copy(r.home, f[4], sizeof(r.home));
        }
        if (last) break;
        line = end + 1;
    }
    kfree(text);
}

int save() {
    fs_policy::Grant grant_(fs_policy::ACCOUNTS | fs_policy::SYSTEM);   // maintenance scope for this operation only
    char* buf = (char*)kmalloc(MAX_USERS * 200);
    int len = 0;
    for (int i = 0; i < nrecs; i++)
        len += ksnprintf(buf + len, 200, "%s:%s:%s:%s:%s\n", recs[i].name, recs[i].salt, recs[i].hash,
                         recs[i].admin ? "admin" : "user", recs[i].home);
    vfs::mkdir("/etc");
    int r = vfs::write_all(PASSWD, buf, len);
    kfree(buf);
    return r;
}

Record* find(const char* name) {
    for (int i = 0; i < nrecs; i++) if (!strcmp(recs[i].name, name)) return &recs[i];
    return nullptr;
}

} // namespace

namespace users {

bool valid_name(const char* n) {
    int len = (int)strlen(n);
    if (len < 1 || len > NAME_MAX) return false;
    for (int i = 0; i < len; i++) {
        char c = n[i];
        bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
        if (!ok || (i == 0 && !(c >= 'a' && c <= 'z'))) return false;
    }
    return true;
}

// Existing directories are never overwritten, and a file occupying a required
// directory is reported as an error rather than silently accepted.
static int ensure_directory(const char* path) {
    vfs::Inode node;
    if (vfs::lookup(path, node)) return node.dir ? vfs::OK : vfs::E_NOTDIR;
    int e = vfs::mkdir(path);
    if (e == vfs::E_EXIST && vfs::lookup(path,node) && node.dir) return vfs::OK;
    return e;
}

int ensure_profile(const User& user) {
    if (!valid_name(user.name)) return vfs::E_INVAL;
    char expected[64];
    const char* root = profile::ROOT;
    ksnprintf(expected,sizeof(expected),"%s/%s",root,user.name);
    if (strcmp(expected,user.home)) {
        root=profile::LEGACY_ROOT;
        ksnprintf(expected,sizeof(expected),"%s/%s",root,user.name);
        if (strcmp(expected,user.home)) return vfs::E_INVAL;
    }
    fs_policy::Grant grant(fs_policy::ACCOUNTS);
    int e=ensure_directory(root);
    if (!e) e=ensure_directory(user.home);
    for (const auto& folder: profile::FOLDERS) {
        if (e) break;
        char path[vfs::PATH_MAX];
        ksnprintf(path,sizeof(path),"%s/%s",user.home,folder.name);
        e=ensure_directory(path);
    }
    return e;
}

bool configured() { load(); return nrecs > 0; }

int add(const char* name, const char* pw, bool admin) {
    fs_policy::Grant grant_(fs_policy::ACCOUNTS | fs_policy::SYSTEM);   // maintenance scope for this operation only
    load();
    if (!valid_name(name)) return vfs::E_INVAL;
    if (find(name)) return vfs::E_EXIST;
    if (nrecs >= MAX_USERS) return vfs::E_NOSPC;
    Record& r = recs[nrecs++];
    copy(r.name, name, sizeof(r.name));
    uint8_t salt[16];
    crypto::random_bytes(salt, sizeof(salt));
    crypto::to_hex(salt, sizeof(salt), r.salt);
    hash_password(r.salt, pw, r.hash);
    r.admin = admin;
    ksnprintf(r.home, sizeof(r.home), "%s/%s", profile::ROOT, name);
    User user{};
    copy(user.name,r.name,sizeof(user.name));
    copy(user.home,r.home,sizeof(user.home));
    user.admin=r.admin;
    int e=ensure_profile(user);
    if (!e) e=save();
    if (e) { nrecs--; return e; }
    return vfs::OK;
}

bool verify(const char* name, const char* pw, User* out) {
    load();
    Record* r = find(name);
    char h[65];
    // hash even for unknown users so timing does not reveal which names exist
    hash_password(r ? r->salt : "00000000000000000000000000000000", pw, h);
    if (!r || !crypto::ct_equal(h, r->hash, 64)) return false;
    if (out) { copy(out->name, r->name, sizeof(out->name)); out->admin = r->admin; copy(out->home, r->home, sizeof(out->home)); }
    return true;
}

int set_password(const char* name, const char* pw) {
    load();
    Record* r = find(name);
    if (!r) return vfs::E_NOENT;
    uint8_t salt[16];
    crypto::random_bytes(salt, sizeof(salt));
    crypto::to_hex(salt, sizeof(salt), r->salt);
    hash_password(r->salt, pw, r->hash);
    return save();
}

int list(User* out, int max) {
    load();
    int n = 0;
    for (int i = 0; i < nrecs && n < max; i++, n++) {
        copy(out[n].name, recs[i].name, sizeof(out[n].name));
        out[n].admin = recs[i].admin;
        copy(out[n].home, recs[i].home, sizeof(out[n].home));
    }
    return n;
}

const char* hostname() {
    static bool loaded;
    if (!loaded) {
        uint8_t* d; uint64_t n;
        if (vfs::read_all("/etc/hostname", &d, &n)) {
            size_t k = 0;
            while (k < n && k < sizeof(host) - 1 && d[k] != '\n' && d[k] != '\r') { host[k] = (char)d[k]; k++; }
            if (k) host[k] = 0;
            kfree(d);
        }
        loaded = true;
    }
    return host;
}

int set_hostname(const char* name) {
    fs_policy::Grant grant_(fs_policy::SETTINGS | fs_policy::SYSTEM);   // maintenance scope for this operation only
    copy(host, name, sizeof(host));
    vfs::mkdir("/etc");
    return vfs::write_all("/etc/hostname", host, strlen(host));
}

void login(const User& u) { session = u; logged_in = true; }
void logout() { logged_in = false; }
const User* current() { return logged_in ? &session : nullptr; }

}
