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
#include "../lib/sync.h"
#include "users.h"
#include "../../common/wallpaper_bmp.h"

namespace {

const appearance::Theme THEMES[] = {
    {"default",  "EnoaOS - modra Aurora",          0x0B3059, 0x07192F},
    {"midnight", "noc - tmave modra do cerne",     0x14213D, 0x05070D},
    {"aurora",   "polarni zare - fialova do zelene", 0x24123A, 0x0B2A26},
    {"forest",   "les - zelene sero",               0x0E2418, 0x07100B},
    {"sunset",   "zapad slunce - vinova do hneda",  0x3A1426, 0x1A0F08},
    {"ocean",    "ocean - tyrkysova do modre",      0x0B2E3A, 0x050F1F},
    {"graphite", "grafit - neutralni sede",         0x23262B, 0x121417},
};
constexpr int N_THEMES = sizeof(THEMES) / sizeof(THEMES[0]);
const appearance::Theme* active = &THEMES[0],*login_active=&THEMES[0];
uint8_t* wallpaper_data[2]{};
const char* config_path(bool login){return login?"/etc/login-wallpaper":"/etc/wallpaper";}
const char* image_path(bool login){return login?"/etc/login-wallpaper.bmp":"/etc/wallpaper.bmp";}
int load_bmp(const char* path,uint8_t*& bytes,uint64_t& size,wallpaper_bmp::Image& im){
    auto* f=vfs::open(path,vfs::O_READ);
    if(!f)return vfs::E_NOENT;
    size=f->node.size;
    if(f->node.dir||size<54||size>wallpaper_bmp::MAX_BYTES){vfs::close(f);return vfs::E_INVAL;}
    bytes=(uint8_t*)kmalloc(size);
    if(!bytes){vfs::close(f);return vfs::E_NOSPC;}
    bool ok=vfs::read(f,bytes,size)==int64_t(size);
    vfs::close(f);
    if(!ok||!wallpaper_bmp::parse(bytes,size,im)){kfree(bytes);bytes=nullptr;return ok?vfs::E_INVAL:vfs::E_IO;}
    return 0;
}
void apply_image(bool login,uint8_t* data,const wallpaper_bmp::Image& im){
    uint8_t* old=wallpaper_data[login];
    {IrqGuard g;wallpaper_data[login]=data;console::set_wallpaper_image(login,im);}
    kfree(old);
}
bool may_change_login(){auto* u=users::current();return u&&u->admin;}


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
const char* current_theme(){return wallpaper_data[0]?"custom":active->name;}
const char* current_login_theme(){return wallpaper_data[1]?"custom":login_active->name;}
void apply_preset(bool login,const Theme* t){
    (login?login_active:active)=t;
    apply_image(login,nullptr,{});
    IrqGuard g;
    if(login)console::set_login_wallpaper(t->top,t->bottom);
    else console::set_wallpaper(t->top,t->bottom);
}
int set_preset(bool login,const char* name){
    if(login&&!may_change_login())return vfs::E_ACCES;
    const Theme* t=find_theme(name);
    if(!t)return vfs::E_NOENT;
    if(t!=&THEMES[0]&&!license::custom_wallpaper())return vfs::E_PERM;
    int e;
    {fs_policy::Grant grant(fs_policy::SETTINGS|fs_policy::SYSTEM);vfs::mkdir("/etc");
     e=vfs::write_all(config_path(login),name,strlen(name));}
    if(!e)apply_preset(login,t);
    return e;
}
int set_theme(const char* name){return set_preset(false,name);}
int set_login_theme(const char* name){return set_preset(true,name);}
int import_wallpaper(bool login,const char* path){
    if(login&&!may_change_login())return vfs::E_ACCES;
    if(!license::custom_wallpaper())return vfs::E_PERM;
    uint8_t* data=nullptr;uint64_t n=0;wallpaper_bmp::Image im;
    int e=load_bmp(path,data,n,im);if(e)return e;
    {fs_policy::Grant grant(fs_policy::SETTINGS|fs_policy::SYSTEM);
     vfs::mkdir("/etc");
     e=vfs::write_all(image_path(login),data,n);
     if(!e)e=vfs::write_all(config_path(login),"custom",6);}
    if(e){kfree(data);return e;}
    apply_image(login,data,im);return 0;
}
void refresh_watermark(){
    if(!license::custom_wallpaper()){
        if(active!=&THEMES[0]||wallpaper_data[0])apply_preset(false,&THEMES[0]);
        if(login_active!=&THEMES[0]||wallpaper_data[1])apply_preset(true,&THEMES[0]);
    }
    IrqGuard g;
    if(license::watermark())console::set_watermark("Aktivujte EnoaOS","Edice Free - příkaz: license");
    else console::set_watermark(nullptr,nullptr);
}
void apply_at_boot(){
    for(unsigned login=0;login<2;login++){
        apply_preset(login,&THEMES[0]);
        if(!license::custom_wallpaper())continue;
        auto* f=vfs::open(config_path(login),vfs::O_READ);
        if(!f)continue;
        char name[32]{};uint64_t n=f->node.size;
        bool ok=n>0&&n<sizeof name&&vfs::read(f,name,n)==int64_t(n);
        vfs::close(f);if(!ok)continue;
        for(unsigned i=0;i<n;i++)if(name[i]<=' '){name[i]=0;break;}
        if(!strcmp(name,"custom")){
            uint8_t* data=nullptr;uint64_t size=0;wallpaper_bmp::Image im;
            if(!load_bmp(image_path(login),data,size,im))apply_image(login,data,im);
        }else if(const Theme* t=find_theme(name))apply_preset(login,t);
    }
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
