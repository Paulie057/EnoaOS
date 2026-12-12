// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "installer.h"
#include "fs_policy.h"
#include "system.h"
#include "../../common/boot_volume.h"
#include "../fs/fat32.h"
#include "../fs/vfs.h"
#include "../lib/crypto.h"
#include "../lib/print.h"
#include "../lib/string.h"
#include "../mm/heap.h"

namespace {

constexpr const char* MNT = "/mnt";
constexpr uint64_t PART_START = 2048;     // 1 MiB alignment

const uint8_t ESP_TYPE[16] = {0x28,0x73,0x2A,0xC1,0x1F,0xF8,0xD2,0x11,0xBA,0x4B,0x00,0xA0,0xC9,0x3E,0xC9,0x3B};

struct [[gnu::packed]] GptHeader {
    char     sig[8];
    uint32_t revision, header_size, header_crc, reserved;
    uint64_t current_lba, backup_lba, first_usable, last_usable;
    uint8_t  disk_guid[16];
    uint64_t entries_lba;
    uint32_t entry_count, entry_size, entries_crc;
};
struct [[gnu::packed]] GptEntry {
    uint8_t  type[16], guid[16];
    uint64_t first, last, attrs;
    uint16_t name[36];
};

void make_guid(uint8_t g[16]) {
    crypto::random_bytes(g, 16);
    g[7] = (g[7] & 0x0F) | 0x40;   // version 4
    g[8] = (g[8] & 0x3F) | 0x80;   // variant
}

// Writes protective MBR + primary and backup GPT with one EFI System Partition.
int write_gpt(BlockDevice* disk, uint64_t* part_first, uint64_t* part_last) {
    if(!disk||disk->parent||!boot_volume::installer_sector_supported(disk->logical_block))return vfs::E_INVAL;
    uint64_t last_lba = disk->sectors - 1;
    if (disk->sectors < PART_START + 70000) return vfs::E_NOSPC;
    auto* buf = (uint8_t*)kcalloc(34, 512);      // MBR + header + 32 entry sectors
    if(!buf)return vfs::E_NOSPC;

    // protective MBR
    uint8_t* mbr = buf;
    uint8_t* e = mbr + 446;
    e[1] = 0x00; e[2] = 0x02; e[3] = 0x00;       // CHS start (0,0,2)
    e[4] = 0xEE;                                  // GPT protective
    e[5] = 0xFF; e[6] = 0xFF; e[7] = 0xFF;
    *(uint32_t*)(e + 8) = 1;
    *(uint32_t*)(e + 12) = last_lba > 0xFFFFFFFF ? 0xFFFFFFFF : (uint32_t)last_lba;
    mbr[510] = 0x55; mbr[511] = 0xAA;

    // partition entries (128 x 128 bytes)
    auto* ents = (GptEntry*)(buf + 2 * 512);
    uint64_t last_usable = last_lba - 33;
    memcpy(ents[0].type, ESP_TYPE, 16);
    make_guid(ents[0].guid);
    ents[0].first = PART_START;
    ents[0].last = last_usable;
    const char* name = "EnoaOS";
    for (int i = 0; name[i]; i++) ents[0].name[i] = (uint16_t)name[i];
    uint32_t ents_crc = crypto::crc32(ents, 128 * 128);

    auto* h = (GptHeader*)(buf + 512);
    memcpy(h->sig, "EFI PART", 8);
    h->revision = 0x00010000;
    h->header_size = 92;
    h->current_lba = 1;
    h->backup_lba = last_lba;
    h->first_usable = 34;
    h->last_usable = last_usable;
    make_guid(h->disk_guid);
    h->entries_lba = 2;
    h->entry_count = 128;
    h->entry_size = 128;
    h->entries_crc = ents_crc;
    h->header_crc = 0;
    h->header_crc = crypto::crc32(h, 92);

    bool ok = block::write(disk, 0, 34, buf);

    // backup: entries at last-32 .. last-1, header at last
    GptHeader backup = *h;
    backup.current_lba = last_lba;
    backup.backup_lba = 1;
    backup.entries_lba = last_lba - 32;
    backup.header_crc = 0;
    backup.header_crc = crypto::crc32(&backup, 92);
    ok = ok && block::write(disk, last_lba - 32, 32, buf + 2 * 512);
    memset(buf, 0, 512);
    memcpy(buf, &backup, sizeof(backup));
    ok = ok && block::write(disk, last_lba, 1, buf);
    kfree(buf);
    *part_first = PART_START;
    *part_last = last_usable;
    return ok ? vfs::OK : vfs::E_IO;
}

BlockDevice* first_partition(BlockDevice* disk) {
    char name[24];
    ksnprintf(name, sizeof(name), "%sp1", disk->name);
    return block::find(name);
}

int mount_target(BlockDevice* part) {
    installer::mkdir_p(MNT);
    if (!fat32::probe(part)) return vfs::E_INVAL;
    vfs::FileSystem* fs = fat32::mount(part);
    if (!fs) return vfs::E_IO;
    if (!vfs::mount(MNT, fs, part->name)) { delete fs; return vfs::E_EXIST; }
    return vfs::OK;
}

void unmount_target() {
    if (vfs::FileSystem* fs = vfs::unmount(MNT)) delete fs;
}

struct Entries { char name[64][96]; bool dir[64]; int n; };

void collect(const char* path, Entries& out) {
    out.n = 0;
    vfs::list(path, [](const vfs::DirEntry& e, void* p) {
        auto* o = (Entries*)p;
        if (o->n >= 64) return false;
        size_t k = strlen(e.name); if (k > 95) k = 95;
        memcpy(o->name[o->n], e.name, k); o->name[o->n][k] = 0;
        o->dir[o->n] = e.dir;
        o->n++;
        return true;
    }, &out);
}

bool skipped(const char* path, const char* const* skip) {
    for (; skip && *skip; skip++) if (!strcmp(path, *skip)) return true;
    return false;
}

void join(char* out, size_t size, const char* dir, const char* name) {
    ksnprintf(out, size, "%s%s%s", dir, (dir[0] && dir[strlen(dir) - 1] == '/') ? "" : "/", name);
}

// system parts of an installation (replaced on upgrade); user data lives elsewhere
const char* const SYSTEM_PATHS[] = {"/EFI", "/EnoaOS", "/bin", "/system", "/readme.txt", nullptr};
const char* const LIVE_ONLY[] = {"/mnt", "/EnoaOS/initrd.img", nullptr};

} // namespace

namespace installer {

int mkdir_p(const char* path) {
    char tmp[vfs::PATH_MAX];
    size_t n = strlen(path);
    if (n >= sizeof(tmp)) return vfs::E_INVAL;
    memcpy(tmp, path, n + 1);
    for (size_t i = 1; i <= n; i++) {
        if (tmp[i] == '/' || tmp[i] == 0) {
            char c = tmp[i]; tmp[i] = 0;
            int e = vfs::mkdir(tmp);
            if (e && e != vfs::E_EXIST) return e;
            tmp[i] = c;
        }
    }
    return vfs::OK;
}

int copy_tree(const char* src, const char* dst, const char* const* skip, int* files) {
    if (skipped(src, skip)) return vfs::OK;
    vfs::Inode n;
    if (!vfs::lookup(src, n)) return vfs::E_NOENT;
    if (!n.dir) {
        uint8_t* data; uint64_t size;
        if (!vfs::read_all(src, &data, &size)) return vfs::E_IO;
        int e = vfs::write_all(dst, data, size);
        kfree(data);
        if (!e && files) (*files)++;
        return e;
    }
    int e = mkdir_p(dst);
    if (e) return e;
    auto* ents = new Entries;
    collect(src, *ents);
    for (int i = 0; i < ents->n && !e; i++) {
        char s[vfs::PATH_MAX], d[vfs::PATH_MAX];
        join(s, sizeof(s), src, ents->name[i]);
        join(d, sizeof(d), dst, ents->name[i]);
        e = copy_tree(s, d, skip, files);
    }
    delete ents;
    return e;
}

int find_targets(Target* out, int max) {
    int n = 0;
    for (int i = 0; i < block::count() && n < max; i++) {
        BlockDevice* d = block::get(i);
        if (d->parent || (strncmp(d->name, "sata", 4) && strncmp(d->name, "nvme", 4))) continue;
        Target& t = out[n++];
        memset(&t, 0, sizeof(t));
        t.disk = d;
        if (!boot_volume::installer_sector_supported(d->logical_block)) continue;
        if (BlockDevice* p = first_partition(d)) {
            if (mount_target(p) == vfs::OK) {
                char v[16];
                if (sys_info::installed_version(MNT, v, sizeof(v)) == vfs::OK) {
                    t.has_enoaos = true;
                    memcpy(t.version, v, sizeof(t.version));
                }
                unmount_target();
            }
        }
    }
    return n;
}

int install_clean(BlockDevice* disk,const char* language,const char* keymap) {
    if(!disk||disk->parent||!boot_volume::installer_sector_supported(disk->logical_block))return vfs::E_INVAL;
    fs_policy::Grant grant_(fs_policy::ALL);   // maintenance scope for this operation only
    uint64_t first, last;
    kprintf("  [1/4] tabulka oddilu GPT...\n");
    int e = write_gpt(disk, &first, &last);
    if (e) return e;
    block::rescan(disk);
    BlockDevice* part = first_partition(disk);
    if (!part) return vfs::E_IO;
    kprintf("  [2/4] formatovani FAT32 (%lu MiB)...\n", part->sectors >> 11);
    e = fat32::format(part, "ENOAOS", first);
    if (e) return e;
    e = mount_target(part);
    if (e) return e;
    kprintf("  [3/4] kopirovani systemu...\n");
    int files = 0;
    e = copy_tree("/", MNT, LIVE_ONLY, &files);
    if (!e) {
        kprintf("  [4/4] konfigurace (%d souboru)...\n", files);
        e = sys_info::write_os_release(MNT, sys_info::version());
    }
    if (!e && language && keymap) {
        e = vfs::write_all("/mnt/etc/keymap", keymap, strlen(keymap));
        if (!e) e = vfs::write_all("/mnt/etc/setup.lang", language, strlen(language));
    }
    unmount_target();
    return e;
}

int upgrade(BlockDevice* disk) {
    if(!disk||disk->parent||!boot_volume::installer_sector_supported(disk->logical_block))return vfs::E_INVAL;
    fs_policy::Grant grant_(fs_policy::ALL);   // maintenance scope for this operation only
    BlockDevice* part = first_partition(disk);
    if (!part) return vfs::E_NOENT;
    int e = mount_target(part);
    if (e) return e;
    char old[16] = "?";
    sys_info::installed_version(MNT, old, sizeof(old));
    // a fresh install of the original layout: forget A/B slots, EnoaBoot
    // starts the files written below (bootstate missing = original layout)
    vfs::unlink("/mnt/EnoaOS/bootstate.0");
    vfs::unlink("/mnt/EnoaOS/bootstate.1");
    vfs::remove_tree("/mnt/EnoaOS/slots");
    // keep the previous kernel for a manual fallback
    uint8_t* k; uint64_t ks;
    if (vfs::read_all("/mnt/EnoaOS/kernel.elf", &k, &ks)) { vfs::write_all("/mnt/EnoaOS/kernel.prev", k, ks); kfree(k); }
    int files = 0;
    for (int i = 0; SYSTEM_PATHS[i] && !e; i++) {
        char dst[vfs::PATH_MAX];
        ksnprintf(dst, sizeof(dst), "%s%s", MNT, SYSTEM_PATHS[i]);
        vfs::Inode n;
        if (!vfs::lookup(SYSTEM_PATHS[i], n)) continue;
        e = copy_tree(SYSTEM_PATHS[i], dst, LIVE_ONLY, &files);
    }
    if (!e) e = sys_info::write_os_release(MNT, sys_info::version());
    kprintf("  %d systemovych souboru aktualizovano (%s -> %s), data uzivatelu zachovana\n", files, old, sys_info::version());
    unmount_target();
    return e;
}

}
