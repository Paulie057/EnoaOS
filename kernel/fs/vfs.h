// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

namespace vfs {

class FileSystem;

struct Inode {
    FileSystem* fs = nullptr;
    uint64_t    id = 0;        // fs-specific (FAT: first cluster, 0 = empty file)
    uint64_t    size = 0;
    bool        dir = false;
    uint64_t    loc = 0;       // fs-specific location of the directory entry (0 = root)
    uint64_t    mtime = 0;     // unix time
    uint64_t    initialized = 0; // exFAT ValidDataLength; other drivers ignore
};

struct DirEntry {
    char     name[128];
    uint64_t size;
    bool     dir;
    uint64_t mtime;
};

using ListFn = bool (*)(const DirEntry& e, void* ctx);   // return false to stop

// Errors (match sys:: values)
enum : int { OK = 0, E_PERM = -1, E_NOENT = -2, E_IO = -5, E_EXIST = -17, E_NOTDIR = -20, E_ISDIR = -21,
             E_INVAL = -22, E_NOSPC = -28, E_ROFS = -30, E_NOTEMPTY = -39,
             E_ACCES = -13 };   // protected system data (fs_policy)

class FileSystem {
public:
    virtual ~FileSystem() = default;
    virtual const char* type() const = 0;
    virtual Inode   root() = 0;
    virtual bool    find(const Inode& dir, const char* name, Inode& out) = 0;
    virtual int64_t read(const Inode& file, uint64_t offset, void* buf, uint64_t len) = 0;
    virtual bool    list(const Inode& dir, ListFn fn, void* ctx) = 0;
    virtual uint64_t total_bytes() { return 0; }
    virtual uint64_t free_bytes()  { return 0; }

    // write support (default: read-only)
    virtual bool    writable() { return false; }
    virtual int64_t write(Inode& file, uint64_t offset, const void* buf, uint64_t len) { return E_ROFS; }
    virtual int     truncate(Inode& file) { return E_ROFS; }
    virtual int     create(const Inode& dir, const char* name, bool is_dir, Inode& out) { return E_ROFS; }
    virtual int     remove(const Inode& dir, const char* name) { return E_ROFS; }
};

enum OpenFlags : uint32_t {
    O_READ   = 1,
    O_WRITE  = 2,
    O_CREATE = 4,
    O_TRUNC  = 8,
    O_APPEND = 16,
    O_EXCL = 32, // O_CREATE: refuse an existing destination
};

struct File {
    Inode    node;
    uint64_t pos;
    uint32_t flags;
};

constexpr int PATH_MAX = 256;

bool  mount(const char* path, FileSystem* fs, const char* source);   // path must exist as a directory (except "/")
FileSystem* unmount(const char* path);                              // returns the fs (caller deletes it)
bool  mount_root(FileSystem* fs, const char* source);
FileSystem* unmount_root();                                          // boot-time probing only
FileSystem* root_fs();
const char* root_source();
struct MountInfo { const char* path; const char* source; FileSystem* fs; };
int   mounts_list(MountInfo* out, int max);

// Paths are absolute ("/bin/hello"); normalize() resolves ".", ".." and relative paths.
bool normalize(const char* cwd, const char* path, char* out, int out_size);
bool lookup(const char* path, Inode& out);
bool list(const char* path, ListFn fn, void* ctx);

// Path aliases: a path under `from` resolves under `to` (case-insensitive,
// whole components, longest `from` wins; to == nullptr keeps the path as is,
// for exceptions). Used for the A/B system slots: /bin -> /EnoaOS/slots/a/bin.
void set_alias(const char* from, const char* to);
// `path` with an alias applied; returns path itself or `buf`.
const char* resolve_alias(const char* path, char* buf, int size);
// Removes a directory tree (files first). OK if it did not exist.
int remove_tree(const char* path);

File*   open(const char* path, uint32_t flags = O_READ, int* error = nullptr);
int64_t read(File* f, void* buf, uint64_t len);
int64_t write(File* f, const void* buf, uint64_t len);
void    close(File* f);

int mkdir(const char* path);
int unlink(const char* path);               // files and empty directories

bool read_all(const char* path, uint8_t** data, uint64_t* size);       // kmalloc'd buffer
int  write_all(const char* path, const void* data, uint64_t size);     // create/replace
const char* strerror(int e);
}
