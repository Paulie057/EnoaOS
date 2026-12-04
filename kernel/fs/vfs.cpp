#include "vfs.h"
#include "../lib/string.h"
#include "../mm/heap.h"

namespace {
vfs::FileSystem* root;
char root_src[32];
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

    // component stack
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

File* open(const char* path) {
    Inode n;
    if (!lookup(path, n) || n.dir) return nullptr;
    auto* f = new File{n, 0};
    return f;
}

int64_t read(File* f, void* buf, uint64_t len) {
    if (f->pos >= f->node.size) return 0;
    if (len > f->node.size - f->pos) len = f->node.size - f->pos;
    int64_t r = f->node.fs->read(f->node, f->pos, buf, len);
    if (r > 0) f->pos += r;
    return r;
}

void close(File* f) { delete f; }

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

}
