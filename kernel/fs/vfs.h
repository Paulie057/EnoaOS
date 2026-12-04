#pragma once
#include <stdint.h>

namespace vfs {

class FileSystem;

struct Inode {
    FileSystem* fs = nullptr;
    uint64_t    id = 0;        // fs-specific (FAT: first cluster)
    uint64_t    size = 0;
    bool        dir = false;
};

struct DirEntry {
    char     name[128];
    uint64_t size;
    bool     dir;
};

using ListFn = bool (*)(const DirEntry& e, void* ctx);   // return false to stop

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
};

struct File {
    Inode    node;
    uint64_t pos;
};

constexpr int PATH_MAX = 256;

bool  mount_root(FileSystem* fs, const char* source);
FileSystem* root_fs();
const char* root_source();

// Paths are absolute ("/bin/hello"); normalize() resolves ".", ".." and relative paths.
bool normalize(const char* cwd, const char* path, char* out, int out_size);
bool lookup(const char* path, Inode& out);
bool list(const char* path, ListFn fn, void* ctx);

File*   open(const char* path);                     // files only
int64_t read(File* f, void* buf, uint64_t len);
void    close(File* f);
bool    read_all(const char* path, uint8_t** data, uint64_t* size);   // kmalloc'd buffer
}
