// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// FAT32 driver: read + write (files, directories, long file names, timestamps).
#include "fat32.h"
#include "../../common/fat32_geometry.h"
#include "../drivers/rtc.h"
#include "../lib/mutex.h"
#include "../lib/string.h"
#include "../mm/heap.h"
#include "../lib/crypto.h"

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
    uint8_t  name[11];
    uint8_t  attr;
    uint8_t  nt_case;
    uint8_t  ctime_tenth;
    uint16_t ctime, cdate, adate;
    uint16_t cluster_hi;
    uint16_t mtime, mdate;
    uint16_t cluster_lo;
    uint32_t size;
};
static_assert(sizeof(RawEntry) == 32, "RawEntry");

constexpr uint8_t  ATTR_DIR = 0x10, ATTR_VOLUME = 0x08, ATTR_LFN = 0x0F, ATTR_ARCHIVE = 0x20;
constexpr uint32_t EOC = 0x0FFFFFF8, EOC_MARK = 0x0FFFFFFF;

char lower(char c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
char upper(char c) { return (c >= 'a' && c <= 'z') ? c - 32 : c; }

bool name_eq(const char* a, const char* b) {
    while (*a && *b) { if (lower(*a) != lower(*b)) return false; a++; b++; }
    return *a == *b;
}

bool short_char_ok(char c) {
    if (c >= 'A' && c <= 'Z') return true;
    if (c >= '0' && c <= '9') return true;
    for (const char* s = "_-$%'@~`!(){}^#&"; *s; s++) if (c == *s) return true;
    return false;
}

uint8_t lfn_checksum(const uint8_t name[11]) {
    uint8_t sum = 0;
    for (int i = 0; i < 11; i++) sum = (uint8_t)(((sum & 1) << 7) + (sum >> 1) + name[i]);
    return sum;
}

void fat_now(uint16_t& date, uint16_t& time) {
    auto t = rtc::now();
    uint16_t y = t.year < 1980 ? 0 : t.year - 1980;
    date = (uint16_t)((y << 9) | (t.month << 5) | t.day);
    time = (uint16_t)((t.hour << 11) | (t.minute << 5) | (t.second / 2));
}

uint64_t fat_to_unix(uint16_t date, uint16_t time) {
    if (!date) return 0;
    rtc::DateTime t{(uint16_t)(1980 + (date >> 9)), (uint8_t)((date >> 5) & 15), (uint8_t)(date & 31),
                    (uint8_t)(time >> 11), (uint8_t)((time >> 5) & 63), (uint8_t)((time & 31) * 2)};
    return rtc::to_unix(t);
}

inline uint64_t make_loc(uint32_t dir_cluster, uint32_t index) { return ((uint64_t)dir_cluster << 32) | index; }

class Fat32 final : public vfs::FileSystem {
public:
    explicit Fat32(BlockDevice* dev) : dev_(dev) {}
    ~Fat32() override { kfree(cbuf_); kfree(sbuf_); }

    bool init() {
        uint8_t sec[512];
        if (!block::read(dev_, 0, 1, sec)) return false;
        fat32_geometry::Geometry g;
        if(!fat32_geometry::parse(sec,dev_->sectors,dev_->logical_block,g))return false;
        spc_=g.spc512;fat_start_=g.fat_start;fat_size_=g.fat512;fat_count_=g.fats;
        data_start_=g.data_start;root_cluster_=g.root;clusters_=g.clusters;
        cluster_bytes_=spc_*512;fsinfo_=g.fsinfo;
        writable_=g.writable&&dev_->write!=nullptr;
        cbuf_=(uint8_t*)kmalloc(cluster_bytes_);
        sbuf_=(uint8_t*)kmalloc(cluster_bytes_);
        if(!cbuf_||!sbuf_)return false;
        if(fsinfo_&&block::read(dev_,fsinfo_,1,sec)&&
           *(uint32_t*)sec==0x41615252&&*(uint32_t*)(sec+484)==0x61417272&&
           *(uint32_t*)(sec+508)==0xaa550000u){
            free_clusters_=*(uint32_t*)(sec+488);
            next_free_=*(uint32_t*)(sec+492);
        }
        // Never perform an unbounded allocation-table scan on a read-only mount.
        if(free_clusters_>clusters_)free_clusters_=writable_?count_free():0;
        if(next_free_<2||next_free_>=clusters_+2)next_free_=2;
        return cbuf_ && sbuf_;
    }

    const char* type() const override { return "fat32"; }
    bool writable() override { return writable_; }
    uint64_t total_bytes() override { return (uint64_t)clusters_ * cluster_bytes_; }
    uint64_t free_bytes() override  { return (uint64_t)free_clusters_ * cluster_bytes_; }

    vfs::Inode root() override { return vfs::Inode{this, root_cluster_, 0, true, 0, 0}; }

    // ------------------------------------------------------------- read side
    bool find(const vfs::Inode& dir, const char* name, vfs::Inode& out) override {
        MutexGuard g(lock_);
        return find_locked((uint32_t)dir.id, name, out, nullptr);
    }

    bool list(const vfs::Inode& dir, vfs::ListFn fn, void* ctx) override {
        MutexGuard g(lock_);
        struct Ctx { vfs::ListFn fn; void* ctx; } c{fn, ctx};
        return iterate((uint32_t)dir.id, [](const vfs::DirEntry& e, const RawEntry&, uint32_t, uint32_t, void* p) {
            auto* c = (Ctx*)p; return c->fn(e, c->ctx);
        }, &c);
    }

    int64_t read(const vfs::Inode& f, uint64_t off, void* buf, uint64_t len) override {
        MutexGuard g(lock_);
        if (off >= f.size) return 0;
        if (len > f.size - off) len = f.size - off;
        uint32_t cl = (uint32_t)f.id;
        for (uint64_t skip = off / cluster_bytes_; skip && valid(cl); skip--) cl = fat_get(cl);
        uint64_t done = 0, in = off % cluster_bytes_;
        while (done < len && valid(cl)) {
            if (!read_cluster(cl, cbuf_)) return done ? (int64_t)done : vfs::E_IO;
            uint64_t n = cluster_bytes_ - in;
            if (n > len - done) n = len - done;
            memcpy((uint8_t*)buf + done, cbuf_ + in, n);
            done += n; in = 0;
            cl = fat_get(cl);
        }
        return (int64_t)done;
    }

    // ------------------------------------------------------------ write side
    int64_t write(vfs::Inode& f, uint64_t off, const void* buf, uint64_t len) override {
        if (!writable_) return vfs::E_ROFS;
        if (!len) return 0;
        MutexGuard g(lock_);
        uint64_t end = off + len;
        uint64_t need = (end + cluster_bytes_ - 1) / cluster_bytes_;

        // make sure the chain is long enough
        if (!f.id) { uint32_t c = alloc_cluster(); if (!c) return vfs::E_NOSPC; f.id = c; }
        uint32_t cl = (uint32_t)f.id;
        for (uint64_t have = 1; have < need; have++) {
            uint32_t nx = fat_get(cl);
            if (!valid(nx)) {
                nx = alloc_cluster();
                if (!nx) { sync_fsinfo(); return vfs::E_NOSPC; }
                fat_set(cl, nx);
            }
            cl = nx;
        }

        cl = (uint32_t)f.id;
        for (uint64_t skip = off / cluster_bytes_; skip; skip--) cl = fat_get(cl);
        uint64_t done = 0, in = off % cluster_bytes_;
        while (done < len && valid(cl)) {
            uint64_t n = cluster_bytes_ - in;
            if (n > len - done) n = len - done;
            if (n != cluster_bytes_ && !read_cluster(cl, cbuf_)) return vfs::E_IO;
            memcpy(cbuf_ + in, (const uint8_t*)buf + done, n);
            if (!write_cluster(cl, cbuf_)) return vfs::E_IO;
            done += n; in = 0;
            cl = fat_get(cl);
        }
        if (end > f.size) f.size = end;
        update_entry(f);
        sync_fsinfo();
        return (int64_t)done;
    }

    int truncate(vfs::Inode& f) override {
        if (!writable_) return vfs::E_ROFS;
        MutexGuard g(lock_);
        if (f.id) free_chain((uint32_t)f.id);
        f.id = 0; f.size = 0;
        update_entry(f);
        sync_fsinfo();
        return vfs::OK;
    }

    int create(const vfs::Inode& dir, const char* name, bool is_dir, vfs::Inode& out) override {
        if (!writable_) return vfs::E_ROFS;
        size_t nlen = strlen(name);
        if (!nlen || nlen > 100 || !strcmp(name, ".") || !strcmp(name, "..")) return vfs::E_INVAL;
        for (const char* c = name; *c; c++)
            if (*c < 32 || *c > 126 || strchr_("/\\:*?\"<>|", *c)) return vfs::E_INVAL;

        MutexGuard g(lock_);
        uint32_t dcl = (uint32_t)dir.id;
        vfs::Inode tmp;
        if (find_locked(dcl, name, tmp, nullptr)) return vfs::E_EXIST;

        uint8_t sname[11]; uint8_t nt = 0; bool lfn = false;
        make_short_name(dcl, name, sname, nt, lfn);
        uint32_t lfn_slots = lfn ? (uint32_t)((nlen + 12) / 13) : 0;

        int64_t first = find_free_slots(dcl, lfn_slots + 1);
        if (first < 0) return (int)first;

        uint32_t new_cl = 0;
        uint16_t date, time; fat_now(date, time);
        if (is_dir) {
            new_cl = alloc_cluster();
            if (!new_cl) return vfs::E_NOSPC;
            memset(sbuf_, 0, cluster_bytes_);
            auto* dot = (RawEntry*)sbuf_;
            memset(dot[0].name, ' ', 11); dot[0].name[0] = '.';
            memset(dot[1].name, ' ', 11); dot[1].name[0] = '.'; dot[1].name[1] = '.';
            uint32_t parent = dcl == root_cluster_ ? 0 : dcl;
            for (int i = 0; i < 2; i++) {
                dot[i].attr = ATTR_DIR; dot[i].mdate = dot[i].cdate = date; dot[i].mtime = dot[i].ctime = time;
            }
            dot[0].cluster_hi = (uint16_t)(new_cl >> 16); dot[0].cluster_lo = (uint16_t)new_cl;
            dot[1].cluster_hi = (uint16_t)(parent >> 16); dot[1].cluster_lo = (uint16_t)parent;
            if (!write_cluster(new_cl, sbuf_)) return vfs::E_IO;
        }

        // long-name entries, highest sequence first
        uint8_t sum = lfn_checksum(sname);
        for (uint32_t i = 0; i < lfn_slots; i++) {
            uint32_t seq = lfn_slots - i;
            RawEntry e{};
            auto* r = (uint8_t*)&e;
            r[0] = (uint8_t)(seq | (i == 0 ? 0x40 : 0));
            r[11] = ATTR_LFN; r[13] = sum;
            static const int offs[13] = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};
            for (int k = 0; k < 13; k++) {
                size_t pos = (seq - 1) * 13 + k;
                uint16_t ch = pos < nlen ? (uint8_t)name[pos] : (pos == nlen ? 0x0000 : 0xFFFF);
                r[offs[k]] = (uint8_t)ch; r[offs[k] + 1] = (uint8_t)(ch >> 8);
            }
            if (!put_slot(dcl, (uint32_t)first + i, e)) return vfs::E_IO;
        }
        RawEntry e{};
        memcpy(e.name, sname, 11);
        e.attr = is_dir ? ATTR_DIR : ATTR_ARCHIVE;
        e.nt_case = nt;
        e.cdate = e.mdate = e.adate = date; e.ctime = e.mtime = time;
        e.cluster_hi = (uint16_t)(new_cl >> 16); e.cluster_lo = (uint16_t)new_cl;
        uint32_t idx = (uint32_t)first + lfn_slots;
        if (!put_slot(dcl, idx, e)) return vfs::E_IO;
        sync_fsinfo();
        out = vfs::Inode{this, new_cl, 0, is_dir, make_loc(dcl, idx), fat_to_unix(date, time)};
        return vfs::OK;
    }

    int remove(const vfs::Inode& dir, const char* name) override {
        if (!writable_) return vfs::E_ROFS;
        MutexGuard g(lock_);
        uint32_t dcl = (uint32_t)dir.id;
        vfs::Inode n; uint32_t lfn_slots = 0;
        if (!find_locked(dcl, name, n, &lfn_slots)) return vfs::E_NOENT;
        if (n.dir) {
            bool empty = true;
            iterate((uint32_t)n.id, [](const vfs::DirEntry&, const RawEntry&, uint32_t, uint32_t, void* p) {
                *(bool*)p = false; return false;
            }, &empty);
            if (!empty) return vfs::E_NOTEMPTY;
        }
        uint32_t idx = (uint32_t)n.loc;
        for (uint32_t i = idx - lfn_slots; i <= idx; i++) {
            RawEntry e;
            if (!get_slot(dcl, i, e)) return vfs::E_IO;
            e.name[0] = 0xE5;
            if (!put_slot(dcl, i, e)) return vfs::E_IO;
        }
        if (n.id) free_chain((uint32_t)n.id);
        sync_fsinfo();
        return vfs::OK;
    }

private:
    using IterFn = bool (*)(const vfs::DirEntry& e, const RawEntry& raw, uint32_t index, uint32_t lfn_slots, void* ctx);

    static const char* strchr_(const char* s, char c) { for (; *s; s++) if (*s == c) return s; return nullptr; }

    bool valid(uint32_t cl) const { return cl >= 2 && cl < clusters_+2 && cl < EOC; }

    bool read_cluster(uint32_t cl, uint8_t* buf)        { return valid(cl)&&block::read(dev_, data_start_ + (uint64_t)(cl - 2) * spc_, spc_, buf); }
    bool write_cluster(uint32_t cl, const uint8_t* buf) { return writable_&&valid(cl)&&block::write(dev_, data_start_ + (uint64_t)(cl - 2) * spc_, spc_, buf); }

    bool load_fat_sector(uint64_t lba) {
        if (lba == fat_lba_) return true;
        if (!block::read(dev_, lba, 1, fat_sec_)) return false;
        fat_lba_ = lba;
        return true;
    }

    uint32_t fat_get(uint32_t cl) {
        if(!valid(cl))return EOC_MARK;
        uint64_t off = (uint64_t)cl * 4;
        if (!load_fat_sector(fat_start_ + off / 512)) return EOC_MARK;
        return *(uint32_t*)(fat_sec_ + off % 512) & 0x0FFFFFFF;
    }

    void fat_set(uint32_t cl, uint32_t val) {
        if(!writable_||!valid(cl))return;
        uint64_t off = (uint64_t)cl * 4;
        uint64_t rel = off / 512;
        if (!load_fat_sector(fat_start_ + rel)) return;
        auto* e = (uint32_t*)(fat_sec_ + off % 512);
        *e = (*e & 0xF0000000) | (val & 0x0FFFFFFF);
        for (uint32_t i = 0; i < fat_count_; i++)                 // write-through to every FAT copy
            block::write(dev_, fat_start_ + i * (uint64_t)fat_size_ + rel, 1, fat_sec_);
    }

    uint32_t count_free() {
        uint32_t n = 0;
        for (uint32_t c = 2; c < clusters_ + 2; c++) if (fat_get(c) == 0) n++;
        return n;
    }

    uint32_t alloc_cluster() {
        if (!free_clusters_) return 0;
        for (uint32_t i = 0; i < clusters_; i++) {
            uint32_t c = 2 + (next_free_ - 2 + i) % clusters_;
            if (fat_get(c) != 0) continue;
            fat_set(c, EOC_MARK);
            memset(sbuf_, 0, cluster_bytes_);
            write_cluster(c, sbuf_);
            free_clusters_--;
            next_free_ = c + 1 >= clusters_ + 2 ? 2 : c + 1;
            return c;
        }
        return 0;
    }

    void free_chain(uint32_t cl) {
        while (valid(cl)) {
            uint32_t nx = fat_get(cl);
            fat_set(cl, 0);
            free_clusters_++;
            if (cl < next_free_) next_free_ = cl;
            cl = nx;
        }
    }

    void sync_fsinfo() {
        if (!fsinfo_) return;
        uint8_t sec[512];
        if (!block::read(dev_, fsinfo_, 1, sec) || *(uint32_t*)sec != 0x41615252) return;
        *(uint32_t*)(sec + 488) = free_clusters_;
        *(uint32_t*)(sec + 492) = next_free_;
        block::write(dev_, fsinfo_, 1, sec);
    }

    // ---- directory slots (32-byte entries addressed by index in the dir's chain)
    uint32_t slot_cluster(uint32_t dcl, uint32_t index, bool extend) {
        uint32_t per = cluster_bytes_ / 32;
        uint32_t cl = dcl;
        for (uint32_t i = 0; i < index / per; i++) {
            uint32_t nx = fat_get(cl);
            if (!valid(nx)) {
                if (!extend) return 0;
                nx = alloc_cluster();
                if (!nx) return 0;
                fat_set(cl, nx);
            }
            cl = nx;
        }
        return cl;
    }

    bool get_slot(uint32_t dcl, uint32_t index, RawEntry& out) {
        uint32_t cl = slot_cluster(dcl, index, false);
        if (!cl || !read_cluster(cl, sbuf_)) return false;
        memcpy(&out, sbuf_ + (index % (cluster_bytes_ / 32)) * 32, 32);
        return true;
    }

    bool put_slot(uint32_t dcl, uint32_t index, const RawEntry& e) {
        uint32_t cl = slot_cluster(dcl, index, true);
        if (!cl || !read_cluster(cl, sbuf_)) return false;
        memcpy(sbuf_ + (index % (cluster_bytes_ / 32)) * 32, &e, 32);
        return write_cluster(cl, sbuf_);
    }

    // first index of `count` consecutive free slots; extends the directory if needed
    int64_t find_free_slots(uint32_t dcl, uint32_t count) {
        uint32_t per = cluster_bytes_ / 32;
        uint32_t run = 0, index = 0;
        uint32_t cl = dcl;
        while (valid(cl)) {
            if (!read_cluster(cl, sbuf_)) return vfs::E_IO;
            for (uint32_t i = 0; i < per; i++, index++) {
                uint8_t b = sbuf_[i * 32];
                if (b == 0x00 || b == 0xE5) { if (++run == count) return index + 1 - count; }
                else run = 0;
            }
            cl = fat_get(cl);
        }
        // directory full: new (zeroed) clusters get appended by put_slot()
        if (index + count - run > 65536) return vfs::E_NOSPC;
        if (free_clusters_ < (count + per - 1) / per) return vfs::E_NOSPC;
        return index - run;
    }

    void update_entry(const vfs::Inode& f) {
        if (!f.loc) return;
        uint32_t dcl = (uint32_t)(f.loc >> 32), idx = (uint32_t)f.loc;
        RawEntry e;
        if (!get_slot(dcl, idx, e)) return;
        e.cluster_hi = (uint16_t)(f.id >> 16); e.cluster_lo = (uint16_t)f.id;
        e.size = f.dir ? 0 : (uint32_t)f.size;
        fat_now(e.mdate, e.mtime);
        e.adate = e.mdate;
        put_slot(dcl, idx, e);
    }

    bool short_exists(uint32_t dcl, const uint8_t sname[11]) {
        struct Ctx { const uint8_t* s; bool hit; } c{sname, false};
        iterate(dcl, [](const vfs::DirEntry&, const RawEntry& r, uint32_t, uint32_t, void* p) {
            auto* c = (Ctx*)p;
            if (!memcmp(r.name, c->s, 11)) { c->hit = true; return false; }
            return true;
        }, &c);
        return c.hit;
    }

    void make_short_name(uint32_t dcl, const char* name, uint8_t out[11], uint8_t& nt, bool& lfn) {
        memset(out, ' ', 11);
        nt = 0; lfn = false;
        const char* dot = nullptr;
        for (const char* c = name; *c; c++) if (*c == '.') dot = c;
        size_t blen = dot ? (size_t)(dot - name) : strlen(name);
        size_t elen = dot ? strlen(dot + 1) : 0;

        // exact 8.3 fit (case expressed via NT flags, like Windows/mtools)?
        bool fits = blen >= 1 && blen <= 8 && elen <= 3 && !(dot && elen == 0);
        bool b_low = false, b_up = false, e_low = false, e_up = false;
        for (size_t i = 0; fits && i < blen; i++) {
            char c = name[i];
            if (c >= 'a' && c <= 'z') b_low = true; else if (c >= 'A' && c <= 'Z') b_up = true;
            if (!short_char_ok(upper(c))) fits = false;
        }
        for (size_t i = 0; fits && i < elen; i++) {
            char c = dot[1 + i];
            if (c >= 'a' && c <= 'z') e_low = true; else if (c >= 'A' && c <= 'Z') e_up = true;
            if (!short_char_ok(upper(c))) fits = false;
        }
        if (fits && !(b_low && b_up) && !(e_low && e_up)) {
            for (size_t i = 0; i < blen; i++) out[i] = (uint8_t)upper(name[i]);
            for (size_t i = 0; i < elen; i++) out[8 + i] = (uint8_t)upper(dot[1 + i]);
            if (b_low) nt |= 0x08;
            if (e_low) nt |= 0x10;
            if (!short_exists(dcl, out)) return;
        }

        // long name + numeric tail basis "NAME~N.EXT"
        lfn = true;
        char base[8]; int bn = 0;
        for (size_t i = 0; i < blen && bn < 6; i++) { char c = upper(name[i]); if (short_char_ok(c)) base[bn++] = c; }
        if (!bn) base[bn++] = '_';
        uint8_t ext[3] = {' ', ' ', ' '}; int en = 0;
        for (size_t i = 0; i < elen && en < 3; i++) { char c = upper(dot[1 + i]); if (short_char_ok(c)) ext[en++] = (uint8_t)c; }
        for (int n = 1; n < 1000; n++) {
            char tail[5]; int tl = 0;
            int v = n; char digits[4]; int dn = 0;
            do { digits[dn++] = (char)('0' + v % 10); v /= 10; } while (v);
            tail[tl++] = '~';
            while (dn) tail[tl++] = digits[--dn];
            int keep = bn; if (keep + tl > 8) keep = 8 - tl;
            memset(out, ' ', 11);
            for (int i = 0; i < keep; i++) out[i] = (uint8_t)base[i];
            for (int i = 0; i < tl; i++) out[keep + i] = (uint8_t)tail[i];
            memcpy(out + 8, ext, 3);
            if (!short_exists(dcl, out)) return;
        }
    }

    bool find_locked(uint32_t dcl, const char* name, vfs::Inode& out, uint32_t* lfn_slots) {
        struct Ctx { const char* name; vfs::Inode* out; Fat32* self; uint32_t dcl; uint32_t lfn; bool found; }
            c{name, &out, this, dcl, 0, false};
        iterate(dcl, [](const vfs::DirEntry& e, const RawEntry& r, uint32_t idx, uint32_t lfn, void* p) {
            auto* c = (Ctx*)p;
            if (!name_eq(e.name, c->name)) return true;
            uint32_t cl = ((uint32_t)r.cluster_hi << 16) | r.cluster_lo;
            if (e.dir && !cl) cl = c->self->root_cluster_;
            *c->out = vfs::Inode{c->self, cl, e.size, e.dir, make_loc(c->dcl, idx), e.mtime};
            c->lfn = lfn;
            c->found = true;
            return false;
        }, &c);
        if (lfn_slots) *lfn_slots = c.lfn;
        return c.found;
    }

    // Walks a directory, assembling long file names. Own buffer: callers may nest.
    bool iterate(uint32_t cl, IterFn fn, void* ctx) {
        auto* buf = (uint8_t*)kmalloc(cluster_bytes_);
        if (!buf) return false;
        char lfn[128]; bool have_lfn = false; uint32_t lfn_count = 0;
        bool ok = true;
        uint32_t index = 0;
        unsigned visited=0;
        while (valid(cl)) {
            if(++visited>clusters_||index>=65536){ok=false;break;}
            if (!read_cluster(cl, buf)) { ok = false; break; }
            for (uint32_t i = 0; i < cluster_bytes_ / 32; i++, index++) {
                auto* e = (RawEntry*)(buf + i * 32);
                if (e->name[0] == 0x00) goto done;
                if (e->name[0] == 0xE5) { have_lfn = false; lfn_count = 0; continue; }
                if (e->attr == ATTR_LFN) {
                    auto* r = (uint8_t*)e;
                    int seq = (r[0] & 0x1F) - 1;
                    if (r[0] & 0x40) { memset(lfn, 0, sizeof(lfn)); have_lfn = true; lfn_count = 0; }
                    lfn_count++;
                    static const int offs[13] = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};
                    for (int k = 0; k < 13; k++) {
                        int pos = seq * 13 + k;
                        uint16_t ch = r[offs[k]] | (r[offs[k] + 1] << 8);
                        if (pos >= 0 && pos < 127 && ch != 0xFFFF) lfn[pos] = ch < 128 ? (char)ch : '?';
                    }
                    continue;
                }
                if (e->attr & ATTR_VOLUME) { have_lfn = false; lfn_count = 0; continue; }

                vfs::DirEntry de{};
                if (have_lfn) {
                    memcpy(de.name, lfn, sizeof(de.name));
                } else {
                    int n = 0;
                    for (int k = 0; k < 8 && e->name[k] != ' '; k++)
                        de.name[n++] = (e->nt_case & 0x08) ? lower((char)e->name[k]) : (char)e->name[k];
                    if (e->name[8] != ' ') {
                        de.name[n++] = '.';
                        for (int k = 8; k < 11 && e->name[k] != ' '; k++)
                            de.name[n++] = (e->nt_case & 0x10) ? lower((char)e->name[k]) : (char)e->name[k];
                    }
                    de.name[n] = 0;
                }
                uint32_t used_lfn = have_lfn ? lfn_count : 0;
                have_lfn = false; lfn_count = 0;
                if (!strcmp(de.name, ".") || !strcmp(de.name, "..")) continue;
                de.dir = e->attr & ATTR_DIR;
                de.size = de.dir ? 0 : e->size;
                de.mtime = fat_to_unix(e->mdate, e->mtime);
                if (!fn(de, *e, index, used_lfn, ctx)) goto done;
            }
            cl = fat_get(cl);
        }
    done:
        kfree(buf);
        return ok;
    }

    BlockDevice* dev_;
    uint32_t spc_ = 0, root_cluster_ = 0, clusters_ = 0, cluster_bytes_ = 0, fat_size_ = 0, fat_count_ = 0;
    uint32_t free_clusters_ = 0xFFFFFFFF, next_free_ = 2;
    uint64_t fat_start_ = 0, data_start_ = 0, fsinfo_ = 0;
    uint8_t* cbuf_ = nullptr;
    uint8_t* sbuf_ = nullptr;
    uint8_t  fat_sec_[512];
    uint64_t fat_lba_ = ~0ULL;
    bool     writable_ = false;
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

int format(BlockDevice* dev, const char* label, uint64_t hidden) {
    if(!dev||!dev->write||(dev->logical_block&&dev->logical_block!=512))return vfs::E_ROFS;
    uint64_t total = dev->sectors;
    if (total < 66600) return vfs::E_NOSPC;                         // ~33 MiB minimum for FAT32
    if (total > 0xFFFFFFFFULL) total = 0xFFFFFFFFULL;
    uint8_t spc = total <= 532480 ? 1 : total <= 16777216 ? 8 : total <= 33554432 ? 16 : total <= 67108864 ? 32 : 64;
    const uint16_t reserved = 32;
    const uint8_t nfats = 2;
    // Microsoft FAT32 spec, FAT size computation
    uint64_t tmp1 = total - reserved;
    uint64_t tmp2 = (256ULL * spc + nfats) / 2;
    uint32_t fat_size = (uint32_t)((tmp1 + tmp2 - 1) / tmp2);

    auto* sec = (uint8_t*)kcalloc(1, 512);
    if(!sec)return vfs::E_NOSPC;
    // ---- boot sector
    uint8_t* b = sec;
    b[0] = 0xEB; b[1] = 0x58; b[2] = 0x90;
    memcpy(b + 3, "ENOAOS  ", 8);
    *(uint16_t*)(b + 11) = 512;
    b[13] = spc;
    *(uint16_t*)(b + 14) = reserved;
    b[16] = nfats;
    b[21] = 0xF8;
    *(uint16_t*)(b + 24) = 63;
    *(uint16_t*)(b + 26) = 255;
    *(uint32_t*)(b + 28) = (uint32_t)hidden;
    *(uint32_t*)(b + 32) = (uint32_t)total;
    *(uint32_t*)(b + 36) = fat_size;
    *(uint32_t*)(b + 44) = 2;            // root cluster
    *(uint16_t*)(b + 48) = 1;            // FSInfo
    *(uint16_t*)(b + 50) = 6;            // backup boot sector
    b[64] = 0x80; b[66] = 0x29;
    uint32_t serial; crypto::random_bytes(&serial, 4);
    *(uint32_t*)(b + 67) = serial;
    memset(b + 71, ' ', 11);
    for (int i = 0; i < 11 && label[i]; i++) b[71 + i] = (uint8_t)upper(label[i]);
    memcpy(b + 82, "FAT32   ", 8);
    b[510] = 0x55; b[511] = 0xAA;
    bool ok = block::write(dev, 0, 1, sec) && block::write(dev, 6, 1, sec);

    // ---- FSInfo
    uint32_t clusters = (uint32_t)((total - reserved - (uint64_t)nfats * fat_size) / spc);
    memset(sec, 0, 512);
    *(uint32_t*)(sec + 0)   = 0x41615252;
    *(uint32_t*)(sec + 484) = 0x61417272;
    *(uint32_t*)(sec + 488) = clusters - 1;   // root uses one
    *(uint32_t*)(sec + 492) = 3;
    *(uint32_t*)(sec + 508) = 0xAA550000;
    ok = ok && block::write(dev, 1, 1, sec) && block::write(dev, 7, 1, sec);

    // ---- FATs (zeroed, then media/EOC/root entries)
    constexpr uint32_t CHUNK = 128;           // sectors per write
    auto* zero = (uint8_t*)kcalloc(CHUNK, 512);
    if(!zero){kfree(sec);return vfs::E_NOSPC;}
    for (uint32_t f = 0; f < nfats && ok; f++) {
        uint64_t start = reserved + (uint64_t)f * fat_size;
        for (uint32_t s = 0; s < fat_size && ok; s += CHUNK) {
            uint32_t n = fat_size - s < CHUNK ? fat_size - s : CHUNK;
            ok = block::write(dev, start + s, n, zero);
        }
        memset(sec, 0, 512);
        ((uint32_t*)sec)[0] = 0x0FFFFFF8;
        ((uint32_t*)sec)[1] = 0x0FFFFFFF;
        ((uint32_t*)sec)[2] = 0x0FFFFFFF;    // root directory, one cluster
        ok = ok && block::write(dev, start, 1, sec);
    }
    // ---- empty root directory cluster
    uint64_t data = reserved + (uint64_t)nfats * fat_size;
    ok = ok && block::write(dev, data, spc, zero);
    kfree(zero);
    kfree(sec);
    return ok ? vfs::OK : vfs::E_IO;
}

}
