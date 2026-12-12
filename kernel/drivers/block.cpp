// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "block.h"
#include "../../common/boot_volume.h"
#include "../lib/print.h"
#include "../lib/string.h"
#include "../mm/heap.h"

namespace {

constexpr int MAX = 32;
BlockDevice* devs[MAX];
int n;

bool part_read(BlockDevice* d, uint64_t lba, uint32_t cnt, void* buf) {
    if (lba > d->sectors || cnt > d->sectors-lba) return false;
    return block::read(d->parent, d->offset + lba, cnt, buf);
}
bool part_write(BlockDevice* d, uint64_t lba, uint32_t cnt, const void* buf) {
    if (lba > d->sectors || cnt > d->sectors-lba) return false;
    return block::write(d->parent, d->offset + lba, cnt, buf);
}

void add_partition(BlockDevice* disk, int idx, uint64_t start, uint64_t count, const char* type,const uint8_t* guid=nullptr) {
    if (n >= MAX || !count || start>=disk->sectors || count>disk->sectors-start) return;
    auto* p = new BlockDevice{};
    ksnprintf(p->name, sizeof(p->name), "%sp%d", disk->name, idx);
    memcpy(p->model, disk->model, sizeof(p->model));
    ksnprintf(p->part_type, sizeof(p->part_type), "%s", type);
    p->sectors = count;
    p->read = part_read;
    p->write = part_write;
    p->parent = disk;
    p->offset = start;
    p->logical_block=disk->logical_block;
    if(guid)memcpy(p->partition_guid,guid,16);
    devs[n++] = p;
}

struct [[gnu::packed]] GptHeader {
    char     sig[8];
    uint32_t revision, header_size, crc, reserved;
    uint64_t current_lba, backup_lba, first_usable, last_usable;
    uint8_t  guid[16];
    uint64_t entries_lba;
    uint32_t entry_count, entry_size, entries_crc;
};
struct [[gnu::packed]] GptEntry {
    uint8_t  type[16], guid[16];
    uint64_t first, last, attrs;
    uint16_t name[36];
};

const uint8_t ESP_GUID[16]  = {0x28,0x73,0x2A,0xC1,0x1F,0xF8,0xD2,0x11,0xBA,0x4B,0x00,0xA0,0xC9,0x3E,0xC9,0x3B};
const uint8_t BDP_GUID[16]  = {0xA2,0xA0,0xD0,0xEB,0xE5,0xB9,0x33,0x44,0x87,0xC0,0x68,0xB6,0xB7,0x26,0x99,0xC7};

bool is_fat(const uint8_t* s) {
    return s[510] == 0x55 && s[511] == 0xAA && (!memcmp(s + 82, "FAT32", 5) || !memcmp(s + 54, "FAT1", 4));
}

void scan(BlockDevice* disk) {
    // Partition LBAs are interpreted as 512-byte sectors below.
    if(disk->logical_block>512){
        kprintf("BLOCK: %s partition scan unsupported logical sector size\n",disk->name);
        return;
    }
    auto* sec = (uint8_t*)kmalloc(block::SECTOR * 2);
    if (!sec)return;
    if (!block::read(disk, 0, 2, sec)) { kfree(sec); return; }

    auto* gpt = (GptHeader*)(sec + 512);
    if (!memcmp(gpt->sig, "EFI PART", 8)) {
        uint32_t esize = gpt->entry_size, count = gpt->entry_count;
        // Current GPT parser supports 512-byte logical sectors only.
        if(!count||count>1024||esize<128||esize>4096||(esize&(esize-1))||gpt->header_size<92||gpt->header_size>512||
           gpt->current_lba!=1||gpt->first_usable>gpt->last_usable||gpt->last_usable>=disk->sectors||
           gpt->backup_lba<=gpt->last_usable||gpt->backup_lba>=disk->sectors||
           boot_volume::crc32(sec+512,gpt->header_size,true)!=gpt->crc){kfree(sec);return;}
        uint32_t secs = (count * esize + 511) / 512;
        if(gpt->entries_lba<2||gpt->entries_lba>=gpt->first_usable||secs>gpt->first_usable-gpt->entries_lba){kfree(sec);return;}
        auto* ents = (uint8_t*)kmalloc(secs * 512);
        if (!ents){kfree(sec);return;}
        if (block::read(disk, gpt->entries_lba, secs, ents)&&
            boot_volume::crc32(ents,uint64_t(count)*esize)==gpt->entries_crc) {
            auto valid=boot_volume::validate_gpt_entries(ents,uint64_t(count)*esize,count,esize,
                        disk->sectors,gpt->first_usable,gpt->last_usable);
            if(valid!=boot_volume::GptEntries::Valid){
                kprintf("GPT: %s rejected (%s)\n",disk->name,boot_volume::gpt_entries_error(valid));
                kfree(ents);kfree(sec);return;
            }
            for (uint32_t i = 0; i < count; i++) {
                auto* e = (GptEntry*)(ents + i * esize);
                static const uint8_t zero[16] = {};
                if (!memcmp(e->type, zero, 16)) continue;
                const char* t = !memcmp(e->type, ESP_GUID, 16) ? "EFI System" :
                                !memcmp(e->type, BDP_GUID, 16) ? "Basic data" : "GPT";
                add_partition(disk, int(i)+1, e->first, e->last - e->first + 1, t,e->guid);
            }
        }
        kfree(ents);
    } else if (is_fat(sec)) {
        // "superfloppy": filesystem directly on the disk, no partition table
    } else if (sec[510] == 0x55 && sec[511] == 0xAA) {
        // Protective MBR is not a usable partition table if GPT is missing.
        for(int i=0;i<4;i++)if(sec[446+i*16+4]==0xee){
            kprintf("GPT: %s rejected (missing primary header)\n",disk->name);
            kfree(sec);return;
        }
        for (int i = 0; i < 4; i++) {
            const uint8_t* e = sec + 446 + i * 16;
            uint8_t type = e[4];
            if (!type) continue;
            uint32_t start = *(const uint32_t*)(e + 8), count = *(const uint32_t*)(e + 12);
            char t[16]; ksnprintf(t, sizeof(t), "MBR 0x%02x", type);
            add_partition(disk, i + 1, start, count, t);
        }
    }
    kfree(sec);
}

} // namespace

namespace block {

void add(BlockDevice* dev) {
    if (n >= MAX) return;
    devs[n++] = dev;
    scan(dev);
}

void rescan(BlockDevice* disk) {
    int w = 0;
    for (int i = 0; i < n; i++) if (devs[i]->parent != disk) devs[w++] = devs[i];
    n = w;                              // old partition objects are leaked on purpose: mounts may still point at them
    scan(disk);
}

void remove(BlockDevice* disk) {
    int w = 0;
    for (int i = 0; i < n; i++) if (devs[i] != disk && devs[i]->parent != disk) devs[w++] = devs[i];
    n = w;                              // objects stay allocated: open files may still reference them
}

int count() { return n; }
BlockDevice* get(int i) { return i < n ? devs[i] : nullptr; }

BlockDevice* find(const char* name) {
    for (int i = 0; i < n; i++) if (!strcmp(devs[i]->name, name)) return devs[i];
    return nullptr;
}

bool read(BlockDevice* d, uint64_t lba, uint32_t cnt, void* buf) {
    if (!d || !d->read || lba > d->sectors || cnt > d->sectors-lba) return false;
    return d->read(d, lba, cnt, buf);
}

bool write(BlockDevice* d, uint64_t lba, uint32_t cnt, const void* buf) {
    if (!d || !d->write || lba > d->sectors || cnt > d->sectors-lba) return false;
    return d->write(d, lba, cnt, buf);
}

}
