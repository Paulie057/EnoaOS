#include "fat32.h"
#include "../lib/mutex.h"
#include "../lib/string.h"
#include "../mm/heap.h"

namespace {

struct [[gnu::packed]] Bpb {
    uint8_t  jmp[3];
    char     oem[8];
    uint16_t bytes_per_sector;
    uint8_t  sectors_per_cluster;
    uint16_t reserved_sectors;
    uint8_t  fat_count;
    uint16_t root_entries;
    uint16_t total16;
    uint8_t  media;
    uint16_t fat_size16;
    uint16_t sectors_per_track, heads;
    uint32_t hidden, total32;
    uint32_t fat_size32;
    uint16_t flags, version;
    uint32_t root_cluster;
    uint16_t fsinfo_sector, backup_boot;
};

struct [[gnu::packed]] RawEntry {
    char     name[11];
    uint8_t  attr;
    uint8_t  nt_case;
    uint8_t  ctime_tenth;
    uint16_t ctime, cdate, adate;
    uint16_t cluster_hi;
    uint16_t mtime, mdate;
    uint16_t cluster_lo;
    uint32_t size;
};

constexpr uint8_t ATTR_DIR = 0x10, ATTR_VOLUME = 0x08, ATTR_LFN = 0x0F;
constexpr uint32_t EOC = 0x0FFFFFF8;

char lower(char c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }

bool name_eq(const char* a, const char* b) {
    while (*a && *b) { if (lower(*a) != lower(*b)) return false; a++; b++; }
    return *a == *b;
}

class Fat32 final : public vfs::FileSystem {
public:
    explicit Fat32(BlockDevice* dev) : dev_(dev) {}

    bool init() {
        uint8_t sec[512];
        if (!block::read(dev_, 0, 1, sec)) return false;
        auto* b = (Bpb*)sec;
        if (b->bytes_per_sector != 512 || !b->sectors_per_cluster || !b->fat_size32 || b->root_entries) return false;
        spc_ = b->sectors_per_cluster;
        fat_start_ = b->reserved_sectors;
        data_start_ = b->reserved_sectors + (uint64_t)b->fat_count * b->fat_size32;
        root_cluster_ = b->root_cluster;
        uint64_t total = b->total32 ? b->total32 : b->total16;
        clusters_ = (uint32_t)((total - data_start_) / spc_);
        cluster_bytes_ = spc_ * 512;
        cbuf_ = (uint8_t*)kmalloc(cluster_bytes_);
        if (b->fsinfo_sector && block::read(dev_, b->fsinfo_sector, 1, sec) && *(uint32_t*)sec == 0x41615252)
            free_clusters_ = *(uint32_t*)(sec + 488);
        return cbuf_ != nullptr;
    }

    const char* type() const override { return "fat32"; }
    uint64_t total_bytes() override { return (uint64_t)clusters_ * cluster_bytes_; }
    uint64_t free_bytes() override  { return free_clusters_ == 0xFFFFFFFF ? 0 : (uint64_t)free_clusters_ * cluster_bytes_; }

    vfs::Inode root() override { return vfs::Inode{this, root_cluster_, 0, true}; }

    bool find(const vfs::Inode& dir, const char* name, vfs::Inode& out) override {
        MutexGuard g(lock_);
        struct Ctx { const char* name; vfs::Inode* out; Fat32* self; bool found; } c{name, &out, this, false};
        iterate((uint32_t)dir.id, [](const vfs::DirEntry& e, uint32_t cl, void* p) {
            auto* c = (Ctx*)p;
            if (!name_eq(e.name, c->name)) return true;
            *c->out = vfs::Inode{c->self, cl ? cl : c->self->root_cluster_, e.size, e.dir};
            c->found = true;
            return false;
        }, &c);
        return c.found;
    }

    bool list(const vfs::Inode& dir, vfs::ListFn fn, void* ctx) override {
        MutexGuard g(lock_);
        struct Ctx { vfs::ListFn fn; void* ctx; } c{fn, ctx};
        return iterate((uint32_t)dir.id, [](const vfs::DirEntry& e, uint32_t, void* p) {
            auto* c = (Ctx*)p; return c->fn(e, c->ctx);
        }, &c);
    }

    int64_t read(const vfs::Inode& f, uint64_t off, void* buf, uint64_t len) override {
        MutexGuard g(lock_);
        if (off >= f.size) return 0;
        if (len > f.size - off) len = f.size - off;
        uint32_t cl = (uint32_t)f.id;
        for (uint64_t skip = off / cluster_bytes_; skip && cl < EOC; skip--) cl = next(cl);
        uint64_t done = 0, in = off % cluster_bytes_;
        while (done < len && cl >= 2 && cl < EOC) {
            if (!read_cluster(cl, cbuf_)) return done ? (int64_t)done : -1;
            uint64_t n = cluster_bytes_ - in;
            if (n > len - done) n = len - done;
            memcpy((uint8_t*)buf + done, cbuf_ + in, n);
            done += n; in = 0;
            cl = next(cl);
        }
        return (int64_t)done;
    }

private:
    using IterFn = bool (*)(const vfs::DirEntry& e, uint32_t first_cluster, void* ctx);

    bool read_cluster(uint32_t cl, uint8_t* buf) {
        return block::read(dev_, data_start_ + (uint64_t)(cl - 2) * spc_, spc_, buf);
    }

    uint32_t next(uint32_t cl) {
        uint64_t off = (uint64_t)cl * 4;
        uint64_t lba = fat_start_ + off / 512;
        if (lba != fat_lba_) {
            if (!block::read(dev_, lba, 1, fat_sec_)) return EOC;
            fat_lba_ = lba;
        }
        return *(uint32_t*)(fat_sec_ + off % 512) & 0x0FFFFFFF;
    }

    // Walks a directory, assembling long file names. Uses its own cluster buffer
    // because callers may nest (find inside lookup).
    bool iterate(uint32_t cl, IterFn fn, void* ctx) {
        auto* buf = (uint8_t*)kmalloc(cluster_bytes_);
        if (!buf) return false;
        char lfn[128]; bool have_lfn = false;
        bool ok = true;
        while (cl >= 2 && cl < EOC) {
            if (!read_cluster(cl, buf)) { ok = false; break; }
            for (uint32_t i = 0; i < cluster_bytes_ / 32; i++) {
                auto* e = (RawEntry*)(buf + i * 32);
                if ((uint8_t)e->name[0] == 0x00) goto done;
                if ((uint8_t)e->name[0] == 0xE5) { have_lfn = false; continue; }
                if (e->attr == ATTR_LFN) {
                    auto* r = (uint8_t*)e;
                    int seq = (r[0] & 0x1F) - 1;
                    if (r[0] & 0x40) { memset(lfn, 0, sizeof(lfn)); have_lfn = true; }
                    static const int offs[13] = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};
                    for (int k = 0; k < 13; k++) {
                        int pos = seq * 13 + k;
                        uint16_t ch = r[offs[k]] | (r[offs[k] + 1] << 8);
                        if (pos < 127 && ch != 0xFFFF) lfn[pos] = ch < 128 ? (char)ch : '?';
                    }
                    continue;
                }
                if (e->attr & ATTR_VOLUME) { have_lfn = false; continue; }

                vfs::DirEntry de{};
                if (have_lfn) {
                    memcpy(de.name, lfn, sizeof(de.name));
                } else {
                    int n = 0;
                    for (int k = 0; k < 8 && e->name[k] != ' '; k++)
                        de.name[n++] = (e->nt_case & 0x08) ? lower(e->name[k]) : e->name[k];
                    if (e->name[8] != ' ') {
                        de.name[n++] = '.';
                        for (int k = 8; k < 11 && e->name[k] != ' '; k++)
                            de.name[n++] = (e->nt_case & 0x10) ? lower(e->name[k]) : e->name[k];
                    }
                    de.name[n] = 0;
                }
                have_lfn = false;
                if (!strcmp(de.name, ".") || !strcmp(de.name, "..")) continue;
                de.dir = e->attr & ATTR_DIR;
                de.size = de.dir ? 0 : e->size;
                uint32_t first = ((uint32_t)e->cluster_hi << 16) | e->cluster_lo;
                if (!fn(de, first, ctx)) goto done;
            }
            cl = next(cl);
        }
    done:
        kfree(buf);
        return ok;
    }

    BlockDevice* dev_;
    uint32_t spc_ = 0, root_cluster_ = 0, clusters_ = 0, cluster_bytes_ = 0;
    uint32_t free_clusters_ = 0xFFFFFFFF;
    uint64_t fat_start_ = 0, data_start_ = 0;
    uint8_t* cbuf_ = nullptr;
    uint8_t  fat_sec_[512];
    uint64_t fat_lba_ = ~0ULL;
    Mutex    lock_;
};

} // namespace

namespace fat32 {

bool probe(BlockDevice* dev) {
    uint8_t sec[512];
    if (!block::read(dev, 0, 1, sec)) return false;
    return sec[510] == 0x55 && sec[511] == 0xAA && !memcmp(sec + 82, "FAT32", 5);
}

vfs::FileSystem* mount(BlockDevice* dev) {
    auto* fs = new Fat32(dev);
    if (!fs->init()) { delete fs; return nullptr; }
    return fs;
}

}
