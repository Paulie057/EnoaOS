// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
//
// exFAT driver (Microsoft exFAT specification 1.00): read and write.
//
// Supported: FAT chains and contiguous (NoFatChain) files, the allocation
// bitmap, directory entry sets with set checksums and name hashes, Unicode
// names (UTF-16, case-insensitive through the volume's up-case table), 512 B
// to 4 KiB sectors and any cluster size. Files this driver allocates always
// use FAT chains; a contiguous file that grows is converted first.
// Not supported: TexFAT, the second FAT, volume dirty tracking.
//
// Inode encoding:
//   id   first cluster | NOFAT (bit 63)
//   loc  0 = root, else (entry index << 32) | parent first cluster | parent NOFAT (bit 63)
#include "exfat.h"
#include "../../common/exfat_entry.h"
#include "../../common/exfat_stream.h"
#include "../../common/utf8.h"
#include "../drivers/rtc.h"
#include "../lib/mutex.h"
#include "../lib/string.h"
#include "../mm/heap.h"

namespace {

constexpr uint64_t NOFAT = 1ULL << 63;
constexpr uint32_t END = 0xFFFFFFFF;
constexpr int MAX_NAME = 255;

enum : uint8_t { T_BITMAP = 0x81, T_UPCASE = 0x82, T_LABEL = 0x83, T_FILE = 0x85, T_STREAM = 0xC0, T_NAME = 0xC1 };
enum : uint16_t { ATTR_DIR = 0x10, ATTR_ARCHIVE = 0x20 };

uint16_t le16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
uint32_t le32(const uint8_t* p) { return (uint32_t)(p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24); }
uint64_t le64(const uint8_t* p) { return le32(p) | (uint64_t)le32(p + 4) << 32; }
void put16(uint8_t* p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
void put32(uint8_t* p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }
void put64(uint8_t* p, uint64_t v) { for (int i = 0; i < 8; i++) p[i] = (uint8_t)(v >> (8 * i)); }

uint32_t timestamp_now() {
    auto t = rtc::now();
    return (uint32_t)((t.year - 1980) << 25 | t.month << 21 | t.day << 16 | t.hour << 11 | t.minute << 5 | t.second / 2);
}
uint64_t timestamp_unix(uint32_t ts) {
    rtc::DateTime t{(uint16_t)(1980 + (ts >> 25)), (uint8_t)((ts >> 21) & 15), (uint8_t)((ts >> 16) & 31),
                    (uint8_t)((ts >> 11) & 31), (uint8_t)((ts >> 5) & 63), (uint8_t)((ts & 31) * 2)};
    return rtc::to_unix(t);
}

// A parsed directory entry set
struct Set {
    uint32_t index;                 // of the File entry in its directory
    uint32_t count;                 // entries including the File entry
    uint16_t attr;
    uint32_t mtime;
    uint8_t  flags;                 // stream GeneralSecondaryFlags
    uint32_t first;
    uint64_t size, valid;
    uint16_t name[MAX_NAME + 1];
    uint8_t  name_len;
};

class ExFat final : public vfs::FileSystem {
public:
    explicit ExFat(BlockDevice* dev) : dev_(dev) {}
    ~ExFat() override { kfree(upcase_); kfree(bitmap_); }

    bool init() {
        uint8_t bs[512];
        if (!block::read(dev_, 0, 1, bs) || memcmp(bs + 3, "EXFAT   ", 8)) return false;
        sector_shift_ = bs[108];
        unsigned shift=unsigned(bs[108])+bs[109];
        if(sector_shift_<9||sector_shift_>12||shift>25)return false;
        if(dev_->logical_block==4096&&sector_shift_!=12)return false;
        cluster_shift_=uint8_t(shift);
        fat_offset_ = le32(bs + 80);
        cluster_heap_ = le32(bs + 88);
        clusters_ = le32(bs + 92);
        root_ = le32(bs + 96);
        cluster_bytes_ = 1u << cluster_shift_;
        uint64_t volume=le64(bs+72);
        uint64_t units=1ULL<<(sector_shift_-9);
        uint64_t cluster_sectors=1ULL<<(cluster_shift_-sector_shift_);
        uint64_t fat_length=le32(bs+84);
        if(!clusters_||clusters_>0xfffffff5u||root_<2||root_>=uint64_t(clusters_)+2||
           !volume||volume>dev_->sectors/units||!fat_length||fat_offset_<24||
           bs[110]!=1||fat_offset_+fat_length>cluster_heap_||
           cluster_heap_>=volume||uint64_t(clusters_)>(volume-cluster_heap_)/cluster_sectors||
           (uint64_t(clusters_)+2)*4>(fat_length<<sector_shift_))return false;

        uint64_t root_count;
        if (!chain_count(root_, (256ULL * 1024 * 1024) >> cluster_shift_, root_count)) return false;

        // root directory: bitmap and up-case table
        uint32_t bitmap_first = 0, upcase_first = 0; uint64_t bitmap_len = 0, upcase_len = 0;
        uint8_t e[32];
        for (uint32_t i = 0; dir_entry(root_, false, i, e, false); i++) {
            if (e[0] == 0) break;
            if (e[0] == T_BITMAP && !(e[1] & 1)) { bitmap_first = le32(e + 20); bitmap_len = le64(e + 24); }
            if (e[0] == T_UPCASE) { upcase_first = le32(e + 20); upcase_len = le64(e + 24); }
            if (i > 4096) break;
        }
        if (!bitmap_first || bitmap_len < (clusters_ + 7) / 8) return false;
        bitmap_bytes_ = (clusters_ + 7) / 8;
        uint64_t bitmap_count;
        uint64_t bitmap_need = (uint64_t(bitmap_bytes_) + cluster_bytes_ - 1) >> cluster_shift_;
        if (!chain_count(bitmap_first, bitmap_need, bitmap_count) || bitmap_count != bitmap_need) return false;
        bitmap_first_ = bitmap_first;
        bitmap_ = (uint8_t*)kmalloc(bitmap_bytes_);
        if (!bitmap_||!read_stream(bitmap_first, false, 0, bitmap_, bitmap_bytes_)) return false;
        free_ = 0;
        for (uint32_t c = 0; c < clusters_; c++) if (!(bitmap_[c / 8] & (1 << (c % 8)))) free_++;

        upcase_ = (uint16_t*)kmalloc(65536 * 2);
        if(!upcase_)return false;
        for (uint32_t i = 0; i < 65536; i++) upcase_[i] = (uint16_t)i;
        for (uint32_t i = 'a'; i <= 'z'; i++) upcase_[i] = (uint16_t)(i - 32);   // used if the table is missing
        if (upcase_first && upcase_len && upcase_len <= 2 * 65536 + 4096) {
            auto* raw = (uint8_t*)kmalloc(upcase_len);
            uint64_t upcase_count;
            uint64_t upcase_need = (upcase_len + cluster_bytes_ - 1) >> cluster_shift_;
            if (raw && chain_count(upcase_first, upcase_need, upcase_count) &&
                upcase_count == upcase_need && read_stream(upcase_first, false, 0, raw, upcase_len)) {
                uint32_t ch = 0;
                for (uint64_t i = 0; i + 1 < upcase_len && ch < 65536; i += 2) {
                    uint16_t v = le16(raw + i);
                    if (v == 0xFFFF && i + 3 < upcase_len) { ch += le16(raw + i + 2); i += 2; continue; }   // identity run
                    upcase_[ch++] = v;
                }
            }
            kfree(raw);
        }
        writable_ = dev_->write!=nullptr&&(!dev_->logical_block||dev_->logical_block==512)&&sector_shift_==9;
        return true;
    }

    const char* type() const override { return "exfat"; }
    vfs::Inode root() override { return vfs::Inode{this, root_, 0, true, 0, 0}; }
    uint64_t total_bytes() override { return (uint64_t)clusters_ << cluster_shift_; }
    uint64_t free_bytes() override { return (uint64_t)free_ << cluster_shift_; }
    bool writable() override { return writable_; }

    bool find(const vfs::Inode& dir, const char* name, vfs::Inode& out) override {
        MutexGuard g(lock_);
        Set s;
        if (!find_set(dir, name, s)) return false;
        out = inode_of(dir, s);
        return valid_allocation(out);
    }

    bool list(const vfs::Inode& dir, vfs::ListFn fn, void* ctx) override {
        MutexGuard g(lock_);
        Set s;
        for (uint32_t i = 0; next_set(dir, i, s); i = s.index + s.count) {
            vfs::DirEntry e{};
            to_utf8(s, e.name, sizeof(e.name));
            e.size = s.size; e.dir = s.attr & ATTR_DIR; e.mtime = timestamp_unix(s.mtime);
            if (!fn(e, ctx)) break;
        }
        return true;
    }

    int64_t read(const vfs::Inode& f, uint64_t off, void* buf, uint64_t len) override {
        MutexGuard g(lock_);
        if (off >= f.size) return 0;
        if (len > f.size - off) len = f.size - off;
        uint64_t initialized = exfat_stream::initialized_read(off, len, f.initialized);
        if (initialized && !read_stream(first_of(f), f.id & NOFAT, off, buf, initialized)) return vfs::E_IO;
        if (len > initialized) memset(static_cast<uint8_t*>(buf) + initialized, 0, len - initialized);
        return (int64_t)len;
    }

    int64_t write(vfs::Inode& f, uint64_t off, const void* buf, uint64_t len) override {
        if (!writable_) return vfs::E_ROFS;
        if (!len) return 0;
        MutexGuard g(lock_);
        if (len > UINT64_MAX - off || !valid_allocation(f)) return vfs::E_IO;
        uint64_t end = off + len;
        int e = ensure_allocated(f, end);
        if (e) return e;
        if (off > f.initialized && !zero_stream(f, f.initialized, off - f.initialized)) return vfs::E_IO;
        if (!write_stream(first_of(f), f.id & NOFAT, off, buf, len)) return vfs::E_IO;
        if (end > f.size) f.size = end;
        if (end > f.initialized) f.initialized = end;
        if (!update_entry(f)) return vfs::E_IO;
        return (int64_t)len;
    }

    int truncate(vfs::Inode& f) override {
        if (!writable_) return vfs::E_ROFS;
        MutexGuard g(lock_);
        if (!valid_allocation(f)) return vfs::E_IO;
        free_chain(first_of(f), f.id & NOFAT, f.size);
        f.id = 0; f.size = 0; f.initialized = 0;
        return update_entry(f) ? vfs::OK : vfs::E_IO;
    }

    int create(const vfs::Inode& dir, const char* name, bool is_dir, vfs::Inode& out) override {
        if (!writable_) return vfs::E_ROFS;
        MutexGuard g(lock_);
        uint16_t uname[MAX_NAME + 1]; int ulen = to_utf16(name, uname);
        if (ulen <= 0) return vfs::E_INVAL;
        for (int i = 0; i < ulen; i++) {
            uint16_t c = uname[i];
            if (c < 32 || c == '"' || c == '*' || c == '/' || c == ':' || c == '<' || c == '>' || c == '?' || c == '\\' || c == '|')
                return vfs::E_INVAL;
        }
        Set existing;
        if (find_set(dir, name, existing)) return vfs::E_EXIST;

        uint32_t names = (uint32_t)(ulen + 14) / 15, count = 2 + names;
        uint32_t index;
        vfs::Inode d = dir;
        if (!free_slots(d, count, index)) return vfs::E_NOSPC;

        uint32_t first = 0; uint64_t size = 0;
        if (is_dir) {                                         // a directory owns one zeroed cluster
            first = alloc_cluster(0, true);
            if (!first) return vfs::E_NOSPC;
            size = cluster_bytes_;
        }
        uint8_t set[32 * 19] = {};
        uint32_t now = timestamp_now();
        uint8_t* fe = set;
        fe[0] = T_FILE; fe[1] = (uint8_t)(count - 1);
        put16(fe + 4, is_dir ? ATTR_DIR : ATTR_ARCHIVE);
        put32(fe + 8, now); put32(fe + 12, now); put32(fe + 16, now);
        uint8_t* se = set + 32;
        se[0] = T_STREAM; se[1] = 1;                          // allocation possible, FAT chain
        se[3] = (uint8_t)ulen;
        put16(se + 4, name_hash(uname, ulen));
        put64(se + 8, size); put32(se + 20, first); put64(se + 24, size);
        for (uint32_t n = 0; n < names; n++) {
            uint8_t* ne = set + 64 + 32 * n;
            ne[0] = T_NAME;
            for (int k = 0; k < 15 && (int)(n * 15 + k) < ulen; k++) put16(ne + 2 + 2 * k, uname[n * 15 + k]);
        }
        put16(fe + 2, set_checksum(set, count));
        for (uint32_t k = 0; k < count; k++)
            if (!dir_entry(dir_first(d), d.id & NOFAT, index + k, set + 32 * k, true)) return vfs::E_IO;
        out = vfs::Inode{this, first, size, is_dir, make_loc(d, index), timestamp_unix(now), size};
        return vfs::OK;
    }

    int remove(const vfs::Inode& dir, const char* name) override {
        if (!writable_) return vfs::E_ROFS;
        MutexGuard g(lock_);
        Set s;
        if (!find_set(dir, name, s)) return vfs::E_NOENT;
        vfs::Inode child = inode_of(dir, s);
        if (!valid_allocation(child)) return vfs::E_IO;
        if (s.attr & ATTR_DIR) {
            Set inner;
            if (next_set(child, 0, inner)) return vfs::E_NOTEMPTY;
        }
        free_chain(s.first, s.flags & 2, s.size);
        uint8_t e[32];
        for (uint32_t k = 0; k < s.count; k++) {
            if (!dir_entry(dir_first(dir), dir.id & NOFAT, s.index + k, e, false)) return vfs::E_IO;
            e[0] &= 0x7F;                                      // in-use bit off
            if (!dir_entry(dir_first(dir), dir.id & NOFAT, s.index + k, e, true)) return vfs::E_IO;
        }
        return vfs::OK;
    }

private:
    BlockDevice* dev_;
    Mutex lock_;
    uint8_t sector_shift_, cluster_shift_;
    uint32_t fat_offset_, cluster_heap_, clusters_, root_, cluster_bytes_;
    uint8_t* bitmap_ = nullptr; uint32_t bitmap_bytes_, bitmap_first_, free_;
    uint16_t* upcase_ = nullptr;
    uint32_t next_free_ = 0;
    bool writable_ = false;

    static uint32_t first_of(const vfs::Inode& f) { return (uint32_t)f.id; }
    static uint32_t dir_first(const vfs::Inode& d) { return (uint32_t)d.id; }
    static uint64_t make_loc(const vfs::Inode& dir, uint32_t index) {
        return ((uint64_t)index << 32) | (uint32_t)dir.id | (dir.id & NOFAT);
    }
    vfs::Inode inode_of(const vfs::Inode& dir, const Set& s) {
        return vfs::Inode{this, s.first | ((s.flags & 2) ? NOFAT : 0), s.size, (s.attr & ATTR_DIR) != 0,
                          make_loc(dir, s.index), timestamp_unix(s.mtime), s.valid};
    }

    // ---- raw I/O (byte granular on top of 512-byte device sectors)
    uint64_t cluster_byte(uint32_t c) const {
        return ((uint64_t)cluster_heap_ << sector_shift_) + ((uint64_t)(c - 2) << cluster_shift_);
    }
    bool rw_bytes(uint64_t at, void* buf, uint64_t len, bool write) {
        auto* p = (uint8_t*)buf;
        uint8_t sec[512];
        while (len) {
            uint64_t lba = at / 512; uint32_t in = (uint32_t)(at % 512);
            if (!in && len >= 512) {
                uint64_t n = len / 512; if (n > 128) n = 128;
                if (!(write ? block::write(dev_, lba, (uint32_t)n, p) : block::read(dev_, lba, (uint32_t)n, p))) return false;
                at += n * 512; p += n * 512; len -= n * 512;
                continue;
            }
            uint32_t n = 512 - in; if (n > len) n = (uint32_t)len;
            if (!block::read(dev_, lba, 1, sec)) return false;
            if (write) { memcpy(sec + in, p, n); if (!block::write(dev_, lba, 1, sec)) return false; }
            else memcpy(p, sec + in, n);
            at += n; p += n; len -= n;
        }
        return true;
    }

    // ---- FAT and bitmap
    uint32_t fat_get(uint32_t c) {
        uint8_t v[4];
        if (!valid(c) || !rw_bytes(((uint64_t)fat_offset_ << sector_shift_) + 4ULL * c, v, 4, false)) return 0;
        return le32(v);
    }
    bool fat_set(uint32_t c, uint32_t value) {
        uint8_t v[4]; put32(v, value);
        return rw_bytes(((uint64_t)fat_offset_ << sector_shift_) + 4ULL * c, v, 4, true);
    }
    bool valid(uint32_t c) const { return c >= 2 && c < clusters_ + 2; }
    uint32_t next(uint32_t c, bool nofat) { return nofat ? c + 1 : fat_get(c); }

    bool chain_count(uint32_t first, uint64_t budget, uint64_t& count) {
        return exfat_stream::chain_count(first, clusters_, budget,
                                         [this](uint32_t c) { return fat_get(c); }, count);
    }
    bool valid_allocation(const vfs::Inode& f) {
        if (!exfat_entry::extent(first_of(f), f.size, f.initialized, clusters_, cluster_shift_,
                                 (f.id & NOFAT) ? 3 : 1, f.dir)) return false;
        if (!f.size || (f.id & NOFAT)) return true;
        uint64_t need = (f.size + cluster_bytes_ - 1) >> cluster_shift_;
        uint64_t count;
        return chain_count(first_of(f), need, count) && count == need;
    }

    bool bitmap_set(uint32_t c, bool used) {
        uint32_t bit = c - 2;
        uint8_t& b = bitmap_[bit / 8];
        bool was = b & (1 << (bit % 8));
        if (was == used) return true;
        if (used) { b |= (uint8_t)(1 << (bit % 8)); free_--; } else { b &= (uint8_t)~(1 << (bit % 8)); free_++; }
        return write_stream(bitmap_first_, false, bit / 8, &b, 1);
    }

    // Allocates a cluster and links it after prev (0 = start of a chain).
    // Directories need zeroed clusters; file data never reads past its size and
    // gaps are zeroed by write(), so file clusters are not cleared twice.
    uint32_t alloc_cluster(uint32_t prev, bool zero) {
        if (!free_) return 0;
        for (uint32_t i = 0; i < clusters_; i++) {
            uint32_t bit = (next_free_ + i) % clusters_;
            if (bitmap_[bit / 8] & (1 << (bit % 8))) continue;
            uint32_t c = bit + 2;
            if (!bitmap_set(c, true) || !fat_set(c, END)) return 0;
            if (zero && !zero_bytes(cluster_byte(c), cluster_bytes_)) return 0;
            if (prev && !fat_set(prev, c)) return 0;
            next_free_ = bit + 1;
            return c;
        }
        return 0;
    }
    bool zero_bytes(uint64_t at, uint64_t len) {
        static uint8_t zero[4096];
        while (len) { uint64_t n = len > sizeof(zero) ? sizeof(zero) : len; if (!rw_bytes(at, zero, n, true)) return false; at += n; len -= n; }
        return true;
    }

    void free_chain(uint32_t c, bool nofat, uint64_t size) {
        if (!valid(c)) return;
        if (nofat) {
            uint64_t n = (size + cluster_bytes_ - 1) >> cluster_shift_;
            for (uint64_t i = 0; i < n; i++) bitmap_set(c + (uint32_t)i, false);
            return;
        }
        for (uint32_t guard = 0; valid(c) && guard < clusters_; guard++) {
            uint32_t nx = fat_get(c);
            fat_set(c, 0);
            bitmap_set(c, false);
            c = nx;
        }
    }

    // ---- streams (file contents, directories)
    bool stream_io(uint32_t first, bool nofat, uint64_t off, uint8_t* p, uint64_t len, bool write) {
        // Never traverse more clusters than the entire volume can contain.
        const uint64_t capacity = uint64_t(clusters_) << cluster_shift_;
        if (off > capacity || len > capacity - off) return false;
        if (!len) return true;
        if (!valid(first)) return false;
        if (nofat && ((off + len - 1) >> cluster_shift_) >= uint64_t(clusters_) + 2 - first)
            return false;
        uint32_t c = first;
        for (uint64_t skip = off >> cluster_shift_; skip && valid(c); skip--) c = next(c, nofat);
        uint64_t in = off & (cluster_bytes_ - 1);
        while (len) {
            if (!valid(c)) return false;
            uint64_t n = cluster_bytes_ - in; if (n > len) n = len;
            // merge physically contiguous clusters into one transfer
            uint32_t run = c;
            while (n < len && next(run, nofat) == run + 1 && valid(run + 1)) {
                uint64_t more = len - n > cluster_bytes_ ? cluster_bytes_ : len - n;
                n += more; run++;
                if (n >= (1u << 20)) break;
            }
            if (!rw_bytes(cluster_byte(c) + in, p, n, write)) return false;
            p += n; len -= n; in = 0;
            c = next(run, nofat);
        }
        return true;
    }
    bool read_stream(uint32_t first, bool nofat, uint64_t off, void* buf, uint64_t len) {
        return stream_io(first, nofat, off, (uint8_t*)buf, len, false);
    }
    bool write_stream(uint32_t first, bool nofat, uint64_t off, const void* buf, uint64_t len) {
        return stream_io(first, nofat, off, (uint8_t*)buf, len, true);
    }
    bool zero_stream(const vfs::Inode& f, uint64_t off, uint64_t len) {
        static uint8_t zero[4096];
        while (len) {
            uint64_t n = len > sizeof(zero) ? sizeof(zero) : len;
            if (!write_stream(first_of(f), f.id & NOFAT, off, zero, n)) return false;
            off += n; len -= n;
        }
        return true;
    }

    // Grows the allocation of f to hold size bytes (FAT chain afterwards).
    int ensure_allocated(vfs::Inode& f, uint64_t size, bool zero = false) {
        if (size > (uint64_t(clusters_) << cluster_shift_)) return vfs::E_NOSPC;
        uint64_t have = (f.size + cluster_bytes_ - 1) >> cluster_shift_;
        uint64_t need = (size + cluster_bytes_ - 1) >> cluster_shift_;
        if (need <= have && first_of(f)) return vfs::OK;
        if (!first_of(f)) have = 0;
        if (f.id & NOFAT) {                                    // contiguous file: write its FAT chain first
            uint32_t c = first_of(f);
            for (uint64_t i = 0; i + 1 < have; i++) if (!fat_set(c + (uint32_t)i, c + (uint32_t)i + 1)) return vfs::E_IO;
            if (have && !fat_set(c + (uint32_t)have - 1, END)) return vfs::E_IO;
            f.id &= ~NOFAT;
        }
        uint32_t last = first_of(f);
        for (uint64_t i = 1; i < have; i++) last = fat_get(last);
        for (uint64_t i = have; i < need; i++) {
            uint32_t c = alloc_cluster(i ? last : 0, zero);
            if (!c) return vfs::E_NOSPC;
            if (!i) f.id = c;
            last = c;
        }
        return vfs::OK;
    }

    // ---- directories
    // read or write the 32-byte entry `index` of a directory stream
    bool dir_entry(uint32_t first, bool nofat, uint32_t index, uint8_t* e, bool write) {
        uint64_t off = (uint64_t)index * 32;
        if (!valid(first) || (off >> cluster_shift_) >= clusters_) return false;
        if (nofat && (off >> cluster_shift_) >= uint64_t(clusters_) + 2 - first) return false;
        uint32_t c = first;
        if (!valid(c) || (off >> cluster_shift_) >= clusters_) return false;
        for (uint64_t skip = off >> cluster_shift_; skip; skip--) { c = next(c, nofat); if (!valid(c)) return false; }
        if (!valid(c)) return false;
        return rw_bytes(cluster_byte(c) + (off & (cluster_bytes_ - 1)), e, 32, write);
    }

    bool next_set(const vfs::Inode& dir, uint32_t from, Set& s) {
        // exFAT directories are at most 256 MiB. Subdirectories also carry
        // their exact DataLength; never parse beyond either bound.
        constexpr uint64_t max_entries = (256ULL * 1024 * 1024) / 32;
        uint64_t limit = dir.loc ? dir.size / 32 : max_entries;
        if (limit > max_entries) return false;
        uint8_t entries[32 * 19];
        for (uint32_t i = from; i < limit; i++) {
            if (!dir_entry(dir_first(dir), dir.id & NOFAT, i, entries, false) || entries[0] == 0) return false;
            if (entries[0] != T_FILE) continue;
            uint32_t count = uint32_t(entries[1]) + 1;
            if (count < 3 || count > 19 || count > limit - i) continue;
            bool complete = true;
            for (uint32_t k = 1; k < count; k++) {
                if (!dir_entry(dir_first(dir), dir.id & NOFAT, i + k, entries + 32 * k, false)) {
                    complete = false;
                    break;
                }
            }
            if (!complete) return false;
            if (!exfat_entry::layout(entries, count)) continue;
            const uint8_t* st = entries + 32;
            s.index = i; s.count = count;
            s.attr = le16(entries + 4); s.mtime = le32(entries + 12);
            s.flags = st[1]; s.name_len = st[3];
            s.valid = le64(st + 8); s.first = le32(st + 20); s.size = le64(st + 24);
            if (!exfat_entry::extent(s.first, s.size, s.valid, clusters_, cluster_shift_,
                                     s.flags, (s.attr & ATTR_DIR) != 0)) continue;
            for (uint32_t k = 0; k < s.name_len; k++)
                s.name[k] = le16(entries + 32 * (2 + k / 15) + 2 + 2 * (k % 15));
            return true;
        }
        return false;
    }

    bool find_set(const vfs::Inode& dir, const char* name, Set& s) {
        uint16_t want[MAX_NAME + 1]; int len = to_utf16(name, want);
        if (len <= 0) return false;
        for (int i = 0; i < len; i++) want[i] = upcase_[want[i]];
        for (uint32_t i = 0; next_set(dir, i, s); i = s.index + s.count) {
            if (s.name_len != len) continue;
            bool same = true;
            for (int k = 0; k < len && same; k++) same = upcase_[s.name[k]] == want[k];
            if (same) return true;
        }
        return false;
    }

    // `count` consecutive unused entries in dir; the directory grows by a
    // cluster when needed (dir is updated: growing may change its chain flags)
    bool free_slots(vfs::Inode& dir, uint32_t count, uint32_t& index) {
        uint64_t total = dir_size(dir) / 32;
        if (!total) return false;
        uint8_t e[32];
        uint32_t run = 0;
        for (uint32_t i = 0; i < total; i++) {
            if (!dir_entry(dir_first(dir), dir.id & NOFAT, i, e, false)) return false;
            if (e[0] == 0) {                                   // end marker: the rest is free
                if (i + count <= total) { index = i - run; return true; }
                run += (uint32_t)(total - i);
                break;
            }
            if (e[0] & 0x80) run = 0;
            else if (++run == count) { index = i + 1 - count; return true; }
        }
        // grow by one cluster; a free run at the end continues into it
        while (run < count) {
            if (total * 32 + cluster_bytes_ > 256ULL * 1024 * 1024) return false;
            if (!dir.loc) {                                    // root: FAT chain, no size field
                uint32_t last = dir_first(dir);
                uint64_t count;
                if (!chain_count(last, (256ULL * 1024 * 1024) >> cluster_shift_, count)) return false;
                for (uint64_t i = 1; i < count; ++i) last = fat_get(last);
                if (!alloc_cluster(last, true)) return false;
            } else {
                vfs::Inode d = dir;
                if (ensure_allocated(d, total * 32 + cluster_bytes_, true)) return false;
                d.size = total * 32 + cluster_bytes_;
                d.initialized = d.size;
                if (!update_entry(d)) return false;
                dir = d;
            }
            total += cluster_bytes_ / 32;
            run += cluster_bytes_ / 32;
        }
        index = (uint32_t)(total - run);
        return true;
    }

    uint64_t dir_size(const vfs::Inode& dir) {
        if (dir.loc) return dir.size;                          // DataLength from the entry set
        {
            uint64_t n;
            if (!chain_count(dir_first(dir), (256ULL * 1024 * 1024) >> cluster_shift_, n)) return 0;
            return n << cluster_shift_;
        }
    }

    bool entry_at(uint64_t loc, uint32_t k, uint8_t* e, bool write = false) {
        uint32_t parent = (uint32_t)loc, index = (uint32_t)((loc >> 32) & 0x7FFFFFFF);
        return dir_entry(parent, loc & NOFAT, index + k, e, write);
    }

    // Rewrites the stream entry (size, first cluster, flags), the modification
    // time and the set checksum of an inode's entry set.
    bool update_entry(const vfs::Inode& f) {
        if (!f.loc) return true;                               // root
        uint8_t set[32 * 19];
        if (!entry_at(f.loc, 0, set) || set[0] != T_FILE) return false;
        uint32_t count = set[1] + 1u;
        if (count < 3 || count > 19) return false;
        for (uint32_t k = 1; k < count; k++) if (!entry_at(f.loc, k, set + 32 * k)) return false;
        if (!exfat_entry::layout(set, count)) return false;
        uint8_t* st = set + 32;
        uint32_t first = first_of(f);
        st[1] = (uint8_t)(1 | ((f.id & NOFAT) ? 2 : 0));       // allocation possible (+ NoFatChain)
        put64(st + 8, f.initialized); put32(st + 20, first); put64(st + 24, f.size);
        uint32_t now = timestamp_now();
        put32(set + 12, now); put32(set + 16, now);
        put16(set + 2, set_checksum(set, count));
        for (uint32_t k = 0; k < count; k++) if (!entry_at(f.loc, k, set + 32 * k, true)) return false;
        return true;
    }

    // ---- checksums and names
    static uint16_t step(uint16_t h, uint8_t b) { return (uint16_t)(((h & 1) ? 0x8000 : 0) + (h >> 1) + b); }
    static uint16_t set_checksum(const uint8_t* set, uint32_t count) {
        return exfat_entry::checksum(set, count);
    }
    uint16_t name_hash(const uint16_t* name, int len) {
        uint16_t h = 0;
        for (int i = 0; i < len; i++) { uint16_t c = upcase_[name[i]]; h = step(h, (uint8_t)c); h = step(h, (uint8_t)(c >> 8)); }
        return h;
    }
    static int to_utf16(const char* s, uint16_t* out) {
        utf8::Decoder dec; int n = 0;
        for (; *s; s++) {
            uint32_t cp;
            if (!dec.feed((uint8_t)*s, cp)) continue;
            if (cp >= 0x10000) {                               // surrogate pair
                if (n + 2 > MAX_NAME) return -1;
                cp -= 0x10000; out[n++] = (uint16_t)(0xD800 | (cp >> 10)); out[n++] = (uint16_t)(0xDC00 | (cp & 0x3FF));
            } else { if (n + 1 > MAX_NAME) return -1; out[n++] = (uint16_t)cp; }
        }
        return n;
    }
    static void to_utf8(const Set& s, char* out, size_t size) {
        size_t n = 0;
        for (int i = 0; i < s.name_len; i++) {
            uint32_t cp = s.name[i];
            if (cp >= 0xD800 && cp < 0xDC00 && i + 1 < s.name_len) { cp = 0x10000 + ((cp - 0xD800) << 10) + (s.name[i + 1] - 0xDC00); i++; }
            char tmp[4]; unsigned k = utf8::encode(cp, tmp);
            if (n + k + 1 > size) break;
            memcpy(out + n, tmp, k); n += k;
        }
        out[n] = 0;
    }
};

} // namespace

namespace exfat {

bool probe(BlockDevice* dev) {
    uint8_t bs[512];
    return block::read(dev, 0, 1, bs) && !memcmp(bs + 3, "EXFAT   ", 8) && bs[510] == 0x55 && bs[511] == 0xAA;
}

vfs::FileSystem* mount(BlockDevice* dev) {
    auto* fs = new ExFat(dev);
    if (!fs->init()) { delete fs; return nullptr; }
    return fs;
}

}
