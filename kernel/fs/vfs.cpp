// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../sys/fs_policy.h"
#include "vfs.h"
#include "../lib/string.h"
#include "../lib/print.h"
#include "../mm/heap.h"
#include "../lib/spinlock.h"
#include "../sched/sched.h"

namespace {

// The VFS runs without the big kernel lock, on several CPUs at once. The
// mount table is guarded by mount_lock; every operation pins the mount it
// works on (busy), and unmount waits until nothing is pinned before the file
// system may be deleted. File systems lock their own state.
struct Mount { char path[64]; vfs::FileSystem* fs; char source[32]; bool used; int busy; };
Mount mounts[8];
SpinLock mount_lock;

const Mount* root_mount() {
    for (auto& m : mounts) if (m.used && !strcmp(m.path, "/")) return &m;
    return nullptr;
}

// longest mount point that is a prefix of path; *rest = remainder ("/..." or "").
// The result is pinned: release it with unpin().
Mount* pin_path(const char* path, const char** rest) {
    SpinGuard g(mount_lock);
    Mount* best = nullptr; size_t best_len = 0;
    for (auto& m : mounts) {
        if (!m.used) continue;
        size_t n = strlen(m.path);
        bool match = !strcmp(m.path, "/") ? true
                   : (!strncmp(path, m.path, n) && (path[n] == 0 || path[n] == '/'));
        if (match && (!best || n > best_len)) { best = &m; best_len = n; }
    }
    if (best) {
        best->busy++;
        if (rest) *rest = !strcmp(best->path, "/") ? path : path + best_len;
    }
    return best;
}

// the mount of a file system an open file lives on; null once it was unmounted
Mount* pin_fs(vfs::FileSystem* fs) {
    SpinGuard g(mount_lock);
    for (auto& m : mounts) if (m.used && m.fs == fs) { m.busy++; return &m; }
    return nullptr;
}

void unpin(Mount* m) { SpinGuard g(mount_lock); m->busy--; }

struct Pin {
    Mount* m;
    explicit Pin(Mount* mount) : m(mount) {}
    ~Pin() { if (m) unpin(m); }
    Pin(const Pin&) = delete;
    Pin& operator=(const Pin&) = delete;
};

void copy_str(char* dst, const char* src, size_t size) {
    size_t n = strlen(src); if (n > size - 1) n = size - 1;
    memcpy(dst, src, n); dst[n] = 0;
}

// "/a/b/c" -> parent "/a/b", name "c"
bool split_parent(const char* path, char* parent, char* name) {
    int len = (int)strlen(path);
    int slash = len - 1;
    while (slash > 0 && path[slash] != '/') slash--;
    if (path[slash] != '/' || slash == len - 1) return false;
    if (slash == 0) { parent[0] = '/'; parent[1] = 0; }
    else { memcpy(parent, path, slash); parent[slash] = 0; }
    int nlen = len - slash - 1;
    if (nlen >= 128) return false;
    memcpy(name, path + slash + 1, nlen); name[nlen] = 0;
    return true;
}
}

namespace vfs {

bool mount(const char* path, FileSystem* fs, const char* source) {
    SpinGuard g(mount_lock);
    for (auto& m : mounts) if (m.used && !strcmp(m.path, path)) return false;
    for (auto& m : mounts) {
        if (m.used || m.busy) continue;
        copy_str(m.path, path, sizeof(m.path));
        copy_str(m.source, source, sizeof(m.source));
        m.fs = fs; m.used = true;
        return true;
    }
    return false;
}

// Takes the mount out of the table, then waits until no operation uses it.
static FileSystem* detach(Mount* m) {
    while (__atomic_load_n(&m->busy, __ATOMIC_ACQUIRE)) sched::sleep_ms(5);
    return m->fs;
}

FileSystem* unmount(const char* path) {
    Mount* found = nullptr;
    {
        SpinGuard g(mount_lock);
        for (auto& m : mounts)
            if (m.used && !strcmp(m.path, path) && strcmp(path, "/")) { m.used = false; found = &m; break; }
    }
    return found ? detach(found) : nullptr;
}

bool mount_root(FileSystem* fs, const char* source) { return mount("/", fs, source); }
FileSystem* unmount_root() {
    Mount* found = nullptr;
    {
        SpinGuard g(mount_lock);
        for (auto& m : mounts) if (m.used && !strcmp(m.path, "/")) { m.used = false; found = &m; break; }
    }
    return found ? detach(found) : nullptr;
}
FileSystem* root_fs() { SpinGuard g(mount_lock); auto* m = root_mount(); return m ? m->fs : nullptr; }
const char* root_source() { SpinGuard g(mount_lock); auto* m = root_mount(); return m ? m->source : ""; }

int mounts_list(MountInfo* out, int max) {
    SpinGuard g(mount_lock);
    int n = 0;
    for (auto& m : mounts) if (m.used && n < max) out[n++] = MountInfo{m.path, m.source, m.fs};
    return n;
}

bool normalize(const char* cwd, const char* path, char* out, int size) {
    char tmp[PATH_MAX * 2];
    int len = 0;
    auto append = [&](const char* s) { while (*s && len < (int)sizeof(tmp) - 1) tmp[len++] = *s++; };
    if (path[0] != '/') { append(cwd ? cwd : "/"); append("/"); }
    append(path);
    tmp[len] = 0;

    int out_len = 0;
    out[0] = 0;
    const char* p = tmp;
    while (*p) {
        while (*p == '/') p++;
        if (!*p) break;
        const char* start = p;
        while (*p && *p != '/') p++;
        int clen = (int)(p - start);
        if (clen == 1 && start[0] == '.') continue;
        if (clen == 2 && start[0] == '.' && start[1] == '.') {
            while (out_len > 0 && out[out_len - 1] != '/') out_len--;
            if (out_len > 0) out_len--;
            out[out_len] = 0;
            continue;
        }
        if (out_len + 1 + clen >= size) return false;
        out[out_len++] = '/';
        memcpy(out + out_len, start, clen);
        out_len += clen;
        out[out_len] = 0;
    }
    if (out_len == 0) { if (size < 2) return false; out[0] = '/'; out[1] = 0; }
    return true;
}

// ------------------------------------------------------------------ aliases
namespace {
struct Alias { char from[48]; char to[64]; bool keep; };
Alias aliases[12]; int alias_count;
char lower_c(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
size_t prefix_ci(const char* path, const char* from) {      // length if `from` is a component prefix of path, else 0
    size_t n = strlen(from);
    for (size_t i = 0; i < n; i++) if (lower_c(path[i]) != lower_c(from[i])) return 0;
    return path[n] == 0 || path[n] == '/' ? n : 0;
}
}

void set_alias(const char* from, const char* to) {
    if (alias_count == 12 || strlen(from) >= 48 || (to && strlen(to) >= 64)) return;
    Alias& a = aliases[alias_count++];
    memcpy(a.from, from, strlen(from) + 1);
    a.keep = !to;
    if (to) memcpy(a.to, to, strlen(to) + 1); else a.to[0] = 0;
}

const char* resolve_alias(const char* path, char* buf, int size) {
    const Alias* best = nullptr; size_t best_len = 0;
    for (int i = 0; i < alias_count; i++) {
        size_t n = prefix_ci(path, aliases[i].from);
        if (n && n > best_len) { best = &aliases[i]; best_len = n; }
    }
    if (!best || best->keep) return path;
    ksnprintf(buf, size, "%s%s", best->to, path + best_len);
    return buf;
}

bool lookup(const char* path, Inode& out) {
    if (path[0] != '/') return false;
    char abuf[PATH_MAX]; path = resolve_alias(path, abuf, sizeof(abuf));
    const char* p;
    Pin pin(pin_path(path, &p));
    if (!pin.m) return false;
    FileSystem* fs = pin.m->fs;
    Inode cur = fs->root();
    char name[128];
    while (*p) {
        while (*p == '/') p++;
        if (!*p) break;
        int n = 0;
        while (*p && *p != '/') { if (n < 127) name[n++] = *p; p++; }
        name[n] = 0;
        if (!cur.dir) return false;
        Inode next;
        if (!fs->find(cur, name, next)) return false;
        cur = next;
    }
    out = cur;
    return true;
}

bool list(const char* path, ListFn fn, void* ctx) {
    char abuf[PATH_MAX]; path = resolve_alias(path, abuf, sizeof(abuf));
    Pin pin(pin_path(path, nullptr));
    Inode dir;
    if (!pin.m || !lookup(path, dir) || !dir.dir) return false;
    return dir.fs->list(dir, fn, ctx);
}

File* open(const char* path, uint32_t flags, int* error) {
    auto fail = [&](int e) -> File* { if (error) *error = e; return nullptr; };
    Pin pin(pin_path(path, nullptr));
    if (!pin.m) return fail(E_NOENT);
    if (flags & (O_WRITE | O_CREATE | O_TRUNC | O_APPEND)) {
        if (int e = fs_policy::check(path, fs_policy::MODIFY)) return fail(e);   // the one gate for changing files
        if (!pin.m->fs->writable()) return fail(E_ROFS);
    }
    char abuf[PATH_MAX]; path = resolve_alias(path, abuf, sizeof(abuf));
    Inode n;
    bool exists=lookup(path,n);
    if(exists && (flags & O_CREATE) && (flags & O_EXCL))return fail(E_EXIST);
    if (!exists) {
        if (!(flags & O_CREATE)) return fail(E_NOENT);
        char parent[PATH_MAX], name[128];
        Inode dir;
        if (!split_parent(path, parent, name) || !lookup(parent, dir)) return fail(E_NOENT);
        if (!dir.dir) return fail(E_NOTDIR);
        int r = dir.fs->create(dir, name, false, n);
        if (r == E_EXIST && !(flags & O_EXCL) && lookup(path, n)) r = OK;   // another CPU created it first
        if (r) return fail(r);
    }
    if (n.dir) return fail(E_ISDIR);
    if (flags & O_TRUNC) { int r = n.fs->truncate(n); if (r) return fail(r); }
    auto* f = new File{n, (flags & O_APPEND) ? n.size : 0, flags ? flags : O_READ};
    return f;
}

int64_t read(File* f, void* buf, uint64_t len) {
    Pin pin(pin_fs(f->node.fs));
    if (!pin.m) return E_IO;                      // its file system was unmounted (drive pulled)
    if (f->pos >= f->node.size) return 0;
    if (len > f->node.size - f->pos) len = f->node.size - f->pos;
    int64_t r = f->node.fs->read(f->node, f->pos, buf, len);
    if (r > 0) f->pos += r;
    return r;
}

int64_t write(File* f, const void* buf, uint64_t len) {
    if (!(f->flags & (O_WRITE | O_APPEND | O_CREATE))) return E_INVAL;
    Pin pin(pin_fs(f->node.fs));
    if (!pin.m) return E_IO;
    if (f->flags & O_APPEND) f->pos = f->node.size;
    int64_t r = f->node.fs->write(f->node, f->pos, buf, len);
    if (r > 0) f->pos += r;
    return r;
}

void close(File* f) { delete f; }

int mkdir(const char* path) {
    if (int e = fs_policy::check(path, fs_policy::MAKE_DIR)) return e;
    char abuf[PATH_MAX]; path = resolve_alias(path, abuf, sizeof(abuf));
    Pin pin(pin_path(path, nullptr));
    Inode n;
    if (lookup(path, n)) return E_EXIST;
    char parent[PATH_MAX], name[128];
    Inode dir;
    if (!split_parent(path, parent, name) || !lookup(parent, dir)) return E_NOENT;
    if (!dir.dir) return E_NOTDIR;
    return dir.fs->create(dir, name, true, n);
}

int unlink(const char* path) {
    if (int e = fs_policy::check(path, fs_policy::REMOVE)) return e;
    char abuf[PATH_MAX]; path = resolve_alias(path, abuf, sizeof(abuf));
    Pin pin(pin_path(path, nullptr));
    char parent[PATH_MAX], name[128];
    Inode dir;
    if (!split_parent(path, parent, name) || !lookup(parent, dir)) return E_NOENT;
    {
        SpinGuard g(mount_lock);
        for (auto& m : mounts) if (m.used && !strcmp(m.path, path)) return E_INVAL;   // mount point
    }
    return dir.fs->remove(dir, name);
}

bool read_all(const char* path, uint8_t** data, uint64_t* size) {
    File* f = open(path);
    if (!f) return false;
    uint64_t n = f->node.size;
    auto* buf = (uint8_t*)kmalloc(n ? n : 1);
    bool ok = buf && read(f, buf, n) == (int64_t)n;
    close(f);
    if (!ok) { kfree(buf); return false; }
    *data = buf; *size = n;
    return true;
}

int write_all(const char* path, const void* data, uint64_t size) {
    int err = 0;
    File* f = open(path, O_WRITE | O_CREATE | O_TRUNC, &err);
    if (!f) return err;
    int64_t r = size ? write(f, data, size) : 0;
    close(f);
    return r == (int64_t)size ? OK : (r < 0 ? (int)r : E_IO);
}

const char* strerror(int e) {
    switch (e) {
    case OK:         return "ok";
    case E_PERM:     return "vase edice EnoaOS to nepovoluje (prikaz license)";
    case E_NOENT:    return "neexistuje";
    case E_IO:       return "chyba vstupu/vystupu";
    case E_EXIST:    return "uz existuje";
    case E_NOTDIR:   return "neni adresar";
    case E_ISDIR:    return "je adresar";
    case E_INVAL:    return "neplatny argument";
    case E_NOSPC:    return "disk je plny";
    case E_ROFS:     return "jen pro cteni";
    case E_ACCES:    return "chranena systemova data";
    case E_NOTEMPTY: return "adresar neni prazdny";
    default:         return "neznama chyba";
    }
}

}

namespace vfs {
namespace {
struct TreeCtx { char names[64][128]; bool dirs[64]; int n; bool more; };
bool collect(const DirEntry& e, void* c) {
    auto* t = (TreeCtx*)c;
    if (!strcmp(e.name, ".") || !strcmp(e.name, "..")) return true;
    if (t->n == 64) { t->more = true; return false; }
    memcpy(t->names[t->n], e.name, strlen(e.name) + 1); t->dirs[t->n] = e.dir; t->n++;
    return true;
}
}
int remove_tree(const char* path) {
    Inode n;
    if (!lookup(path, n)) return OK;
    if (!n.dir) return unlink(path);
    auto* t = new TreeCtx;
    if (!t) return E_IO;
    int e = OK;
    for (int round = 0; round < 1000 && !e; round++) {          // batches of 64 entries
        t->n = 0; t->more = false;
        list(path, collect, t);
        if (!t->n) break;
        for (int i = 0; i < t->n && !e; i++) {
            char child[PATH_MAX];
            ksnprintf(child, sizeof(child), "%s/%s", path, t->names[i]);
            e = t->dirs[i] ? remove_tree(child) : unlink(child);
        }
    }
    delete t;
    return e ? e : unlink(path);
}
}
