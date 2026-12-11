// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "appearance.h"
#include "../../common/app_layout.h"
#include "../../common/elf_image.h"
#include "fs_policy.h"
#include "license.h"
#include "../drivers/console.h"
#include "../fs/vfs.h"
#include "../lib/print.h"
#include "../lib/string.h"
#include "../mm/heap.h"

namespace {

const appearance::Theme THEMES[] = {
    {"default",  "EnoaOS - tmava modrosediva",     0x10131A, 0x10131A},
    {"midnight", "noc - tmave modra do cerne",     0x14213D, 0x05070D},
    {"aurora",   "polarni zare - fialova do zelene", 0x24123A, 0x0B2A26},
    {"forest",   "les - zelene sero",               0x0E2418, 0x07100B},
    {"sunset",   "zapad slunce - vinova do hneda",  0x3A1426, 0x1A0F08},
    {"ocean",    "ocean - tyrkysova do modre",      0x0B2E3A, 0x050F1F},
    {"graphite", "grafit - neutralni sede",         0x23262B, 0x121417},
};
constexpr int N_THEMES = sizeof(THEMES) / sizeof(THEMES[0]);
const appearance::Theme* active = &THEMES[0];

const appearance::Theme* find_theme(const char* name) {
    for (auto& t : THEMES) if (!strcmp(t.name, name)) return &t;
    return nullptr;
}

const char* edition_required(const char* bundle) {
    if (!strcmp(bundle, "enoasoft")) return "EnoaSoft";
    return nullptr;
}

bool bundle_allowed(const char* bundle) {
    if (!strcmp(bundle, "enoasoft")) return license::enoasoft_bundle();
    return true;
}

} // namespace

namespace appearance {

const Theme* themes(int* count) { *count = N_THEMES; return THEMES; }
const char* current_theme() { return active->name; }

int set_theme(const char* name) {
    fs_policy::Grant grant_(fs_policy::SETTINGS | fs_policy::SYSTEM);   // maintenance scope for this operation only
    const Theme* t = find_theme(name);
    if (!t) return vfs::E_NOENT;
    if (t != &THEMES[0] && !license::custom_wallpaper()) return vfs::E_PERM;
    active = t;
    console::set_wallpaper(t->top, t->bottom);
    vfs::mkdir("/etc");
    return vfs::write_all("/etc/wallpaper", t->name, strlen(t->name));
}

void refresh_watermark() {
    if (license::watermark()) console::set_watermark("Aktivujte EnoaOS", "Edice Free - příkaz: license");
    else console::set_watermark(nullptr, nullptr);
    if (!license::custom_wallpaper() && active != &THEMES[0]) {   // license removed: back to default
        active = &THEMES[0];
        console::set_wallpaper(active->top, active->bottom);
    }
}

void apply_at_boot() {
    uint8_t* d; uint64_t n;
    if (license::custom_wallpaper() && vfs::read_all("/etc/wallpaper", &d, &n)) {
        char name[32]; size_t k = 0;
        while (k < n && k < sizeof(name) - 1 && d[k] > ' ') { name[k] = (char)d[k]; k++; }
        name[k] = 0;
        kfree(d);
        if (const Theme* t = find_theme(name)) active = t;
    }
    console::set_wallpaper(active->top, active->bottom);
    refresh_watermark();
}

} // namespace appearance

namespace bundles {

// vfs::list holds the file system lock while it calls back, so collect names
// first and touch the file system only afterwards.
struct Names { char name[24][64]; bool dir[24]; int n; };

void collect(const char* path, Names& out) {
    out.n = 0;
    vfs::list(path, [](const vfs::DirEntry& e, void* p) {
        auto* o = (Names*)p;
        if (o->n >= 24) return false;
        size_t k = strlen(e.name); if (k > 63) k = 63;
        memcpy(o->name[o->n], e.name, k); o->name[o->n][k] = 0;
        o->dir[o->n] = e.dir;
        o->n++;
        return true;
    }, &out);
}

int list(Bundle* out, int max) {
    auto* names = new Names;
    collect("/system/bundles", *names);
    int n = 0;
    for (int i = 0; i < names->n && n < max; i++) {
        if (!names->dir[i] || !app_layout::valid_id(names->name[i])) continue;
        Bundle& b = out[n++];
        memset(&b, 0, sizeof(b));
        size_t k = strlen(names->name[i]); if (k > sizeof(b.name) - 1) k = sizeof(b.name) - 1;
        memcpy(b.name, names->name[i], k);
        char path[96]; ksnprintf(path, sizeof(path), "%s/%s", app_layout::NATIVE,b.name);
        vfs::Inode node;
        b.installed = vfs::lookup(path,node)&&node.dir;
        if(!b.installed){ksnprintf(path,sizeof(path),"%s/%s",app_layout::LEGACY,b.name);b.installed=vfs::lookup(path,node)&&node.dir;}
        b.allowed = bundle_allowed(b.name);
        b.requires_edition = edition_required(b.name);
    }
    delete names;
    return n;
}

int ensure_layout(){
    fs_policy::Grant g(fs_policy::SYSTEM);
    const char* roots[]={app_layout::NATIVE,app_layout::X86,app_layout::DATA};
    for(auto root:roots){
        vfs::Inode node;
        if(vfs::lookup(root,node)){if(!node.dir)return vfs::E_NOTDIR;continue;}
        int e=vfs::mkdir(root);if(e)return e;
    }
    return vfs::OK;
}

// Install a developer-built native executable as its own application.
// The source is read before acquiring the maintenance grant. No automatic
// execution; the regular ELF loader remains the final execution gate.
int install_local(const char* name,const char* source,bool* installed32){
    if(installed32)*installed32=false;
    if(!app_layout::valid_id(name)||!source||source[0]!='/')return vfs::E_INVAL;
    char dir[vfs::PATH_MAX],dst[vfs::PATH_MAX],reserved[vfs::PATH_MAX];
    vfs::Inode node;
    // Keep package IDs unique across both architectures and legacy bundles.
    const char* roots[]={app_layout::NATIVE,app_layout::X86,app_layout::LEGACY,"/system/bundles"};
    for(auto root:roots){
        ksnprintf(reserved,sizeof(reserved),"%s/%s",root,name);
        if(vfs::lookup(reserved,node))return vfs::E_EXIST;
    }
    if(!vfs::lookup(source,node)||node.dir)return vfs::E_NOENT;
    if(node.size<52||node.size>16*1024*1024)return vfs::E_INVAL;
    uint8_t* bytes;uint64_t size;
    if(!vfs::read_all(source,&bytes,&size))return vfs::E_IO;
    elf_image::Image image;
    if(!elf_image::validate(bytes,size,image)){kfree(bytes);return vfs::E_INVAL;}
    bool x86=image.abi==elf_image::Abi::I386;
    if(x86){
        for(unsigned i=0;i<image.phnum;i++){
            auto segment=elf_image::segment(bytes,image,i);
            if(segment.type==1&&segment.memsz&&segment.vaddr+segment.memsz>=0xBFEFF000ULL){
                kfree(bytes);return vfs::E_INVAL;
            }
        }
    }
    ksnprintf(dir,sizeof(dir),"%s/%s",x86?app_layout::X86:app_layout::NATIVE,name);
    ksnprintf(dst,sizeof(dst),"%s/%s",dir,name);
    fs_policy::Grant g(fs_policy::SYSTEM);
    int e=ensure_layout();
    bool created=false;
    if(!e){e=vfs::mkdir(dir);created=!e;}
    if(!e){
        int error=0;auto* f=vfs::open(dst,vfs::O_WRITE|vfs::O_CREATE|vfs::O_EXCL,&error);
        if(!f)e=error?error:vfs::E_IO;
        else {
            if(vfs::write(f,bytes,size)!=(int64_t)size)e=vfs::E_IO;
            vfs::close(f);
            if(e)vfs::unlink(dst);
        }
    }
    if(e&&created)vfs::unlink(dir);
    kfree(bytes);if(!e&&installed32)*installed32=x86;return e;
}

int install(const char* name) {
    if(!app_layout::valid_id(name))return vfs::E_INVAL;
    fs_policy::Grant grant_(fs_policy::SYSTEM);   // maintenance scope for this operation only
    if (!bundle_allowed(name)) return vfs::E_PERM;
    char src[96], dst[96];
    ksnprintf(src, sizeof(src), "/system/bundles/%s", name);
    ksnprintf(dst, sizeof(dst), "%s/%s",app_layout::NATIVE,name);
    vfs::Inode n;
    if (!vfs::lookup(src, n) || !n.dir) return vfs::E_NOENT;
    int e=ensure_layout();if(e)return e;
    e = vfs::mkdir(dst);
    if (e && e != vfs::E_EXIST) return e;

    auto* names = new Names;
    collect(src, *names);
    int err = 0;
    for (int i = 0; i < names->n && !err; i++) {
        if (names->dir[i]) continue;
        char from[200], to[200];
        ksnprintf(from, sizeof(from), "%s/%s", src, names->name[i]);
        ksnprintf(to, sizeof(to), "%s/%s", dst, names->name[i]);
        uint8_t* data; uint64_t size;
        if (!vfs::read_all(from, &data, &size)) { err = vfs::E_IO; break; }
        err = vfs::write_all(to, data, size);
        kfree(data);
    }
    delete names;
    return err;
}

}
