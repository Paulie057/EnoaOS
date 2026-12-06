// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "vfs.h"
#include "../lib/string.h"
#include "../mm/heap.h"

namespace {
vfs::FileSystem* root;
char root_src[32];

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

bool mount_root(FileSystem* fs, const char* source) {
    if (root) return false;
    root = fs;
    size_t n = strlen(source); if (n > sizeof(root_src) - 1) n = sizeof(root_src) - 1;
    memcpy(root_src, source, n); root_src[n] = 0;
    return true;
}

FileSystem* root_fs() { return root; }
const char* root_source() { return root_src; }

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

bool lookup(const char* path, Inode& out) {
    if (!root || path[0] != '/') return false;
    Inode cur = root->root();
    const char* p = path;
    char name[128];
    while (*p) {
        while (*p == '/') p++;
        if (!*p) break;
        int n = 0;
        while (*p && *p != '/') { if (n < 127) name[n++] = *p; p++; }
        name[n] = 0;
        if (!cur.dir) return false;
        Inode next;
        if (!root->find(cur, name, next)) return false;
        cur = next;
    }
    out = cur;
    return true;
}

bool list(const char* path, ListFn fn, void* ctx) {
    Inode dir;
    if (!lookup(path, dir) || !dir.dir) return false;
    return dir.fs->list(dir, fn, ctx);
}

File* open(const char* path, uint32_t flags, int* error) {
    auto fail = [&](int e) -> File* { if (error) *error = e; return nullptr; };
    if (!root) return fail(E_NOENT);
    if ((flags & (O_WRITE | O_CREATE | O_TRUNC | O_APPEND)) && !root->writable()) return fail(E_ROFS);
    Inode n;
    if (!lookup(path, n)) {
        if (!(flags & O_CREATE)) return fail(E_NOENT);
        char parent[PATH_MAX], name[128];
        Inode dir;
        if (!split_parent(path, parent, name) || !lookup(parent, dir)) return fail(E_NOENT);
        if (!dir.dir) return fail(E_NOTDIR);
        int r = root->create(dir, name, false, n);
        if (r) return fail(r);
    }
    if (n.dir) return fail(E_ISDIR);
    if (flags & O_TRUNC) { int r = n.fs->truncate(n); if (r) return fail(r); }
    auto* f = new File{n, (flags & O_APPEND) ? n.size : 0, flags ? flags : O_READ};
    return f;
}

int64_t read(File* f, void* buf, uint64_t len) {
    if (f->pos >= f->node.size) return 0;
    if (len > f->node.size - f->pos) len = f->node.size - f->pos;
    int64_t r = f->node.fs->read(f->node, f->pos, buf, len);
    if (r > 0) f->pos += r;
    return r;
}

int64_t write(File* f, const void* buf, uint64_t len) {
    if (!(f->flags & (O_WRITE | O_APPEND | O_CREATE))) return E_INVAL;
    if (f->flags & O_APPEND) f->pos = f->node.size;
    int64_t r = f->node.fs->write(f->node, f->pos, buf, len);
    if (r > 0) f->pos += r;
    return r;
}

void close(File* f) { delete f; }

int mkdir(const char* path) {
    if (!root) return E_NOENT;
    Inode n;
    if (lookup(path, n)) return E_EXIST;
    char parent[PATH_MAX], name[128];
    Inode dir;
    if (!split_parent(path, parent, name) || !lookup(parent, dir)) return E_NOENT;
    if (!dir.dir) return E_NOTDIR;
    return root->create(dir, name, true, n);
}

int unlink(const char* path) {
    if (!root) return E_NOENT;
    char parent[PATH_MAX], name[128];
    Inode dir;
    if (!split_parent(path, parent, name) || !lookup(parent, dir)) return E_NOENT;
    return root->remove(dir, name);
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
    case E_NOTEMPTY: return "adresar neni prazdny";
    default:         return "neznama chyba";
    }
}

}
