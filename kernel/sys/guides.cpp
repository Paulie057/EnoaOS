// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "guides.h"
#include "installer.h"
#include "users.h"
#include "system.h"
#include "../drivers/console.h"
#include "../drivers/keyboard.h"
#include "../fs/vfs.h"
#include "../lib/print.h"
#include "../lib/string.h"
#include "../lib/sync.h"
#include "../../common/utf8.h"

namespace {
struct Dialog {
    const char* app;
    const char* next;
    ~Dialog(){IrqGuard g;console::show_terminal(true);}
    void draw(const char* title,const char* value,bool choices=false,int layout=-1,int color=0,bool palette=false) {
        IrqGuard g; console::wizard(app,title,value,next,choices,layout,color,palette);
    }
    void note(const char* title,const char* value) {
        draw(title,value);
        for(;;){int k=keyboard::getchar();if(k=='\n'||k==27)return;}
    }
    int choose(const char* title,const char* const* options,int count,int layout=-2) {
        int selected=0;
        for(;;) {
            draw(title,options[selected],true,layout==-1?selected:layout,layout>=0?selected:0,layout>=0);
            int k=keyboard::getchar();
            if(k==27)return -1;
            if(k=='\n')return selected;
            if(k>='1' && k<'1'+count)selected=k-'1';
            if(k==16)selected=(selected+count-1)%count;
            if(k==14||k=='\t')selected=(selected+1)%count;
            if(k>=1 && k<=3 && layout>=-1)selected=k-1;
        }
    }
    bool field(const char* title,char* value,unsigned size,bool secret=false) {
        unsigned n=0; value[0]=0;
        utf8::Decoder dec;
        for(;;) {
            char mask[128]={};
            unsigned len=0;
            for(unsigned i=0;i<n && len+1<sizeof(mask);++i)
                if((uint8_t(value[i])&0xc0)!=0x80)mask[len++]='*';
            draw(title,secret?mask:value);
            uint8_t c=keyboard::getchar();
            if(c==27)return false;
            if(c=='\n')return true;
            if(c==8){n=utf8::previous_start(value,n);value[n]=0;dec.reset();continue;}
            uint32_t cp;
            if(!dec.feed(c,cp)||cp<32||cp==127)continue;
            char bytes[4];unsigned m=utf8::encode(cp,bytes);
            if(n+m<size){memcpy(value+n,bytes,m);n+=m;value[n]=0;}
        }
    }
};
}

namespace {
bool write_page(const char* path,const char* name,int layout,int theme,Dialog& d) {
    int err=0;
    auto* file=vfs::open(path,vfs::O_CREATE|vfs::O_WRITE|vfs::O_EXCL,&err);
    if(!file){d.note("Soubor se nepodařilo vytvořit",vfs::strerror(err));return false;}
    const char* colors[]={"#74d7cb","#dfa665","#ac9de3"};
    char html[1600];
    int bytes=ksnprintf(html,sizeof(html),"<!doctype html>\n<html lang=\"cs\"><head><meta charset=\"utf-8\">"
        "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\"><title>%s</title>"
        "<style>*{box-sizing:border-box}body{margin:0;color:#21384c;background:#f0f3f4;font:1rem system-ui}%s"
        "header{background:%s;padding:3rem}main{padding:2rem}section{display:flex;gap:1rem;flex-wrap:wrap}"
        "article{background:white;border-radius:12px;padding:1rem}</style></head>"
        "<body><header>%s</header><main><h1>%s</h1>%s</main></body></html>\n",name,
        layout==1?"body{display:grid;grid-template-columns:1fr 2fr;min-height:100vh}":"",
        colors[theme],name,layout==2?"Moje projekty":"Moje stránka",
        layout==2?"<section><article>Projekt 1</article><article>Projekt 2</article><article>Projekt 3</article></section>":"<p>Tady začíná můj projekt.</p>");
    bool saved=vfs::write(file,html,bytes)==bytes;
    vfs::close(file);
    if(!saved){vfs::unlink(path);d.note("Zápis selhal",path);}
    return saved;
}

bool create_page(Dialog& d,char* project) {
    const char* layouts[]={"Titulní stránka","Postranní panel","Galerie projektů"};
    int layout=d.choose("Jak má stránka vypadat?",layouts,3,-1);
    if(layout<0)return false;
    const char* themes[]={"Máta","Jantar","Levandule"};
    int theme=d.choose("Vyber barvu stránky",themes,3,layout);
    if(theme<0)return false;
    char name[48];
    if(!d.field(project ? "Název nového projektu" : "Název souboru bez přípony",name,sizeof(name)))return false;
    if(!users::valid_name(name)){d.note("Zvol krátké jméno malými písmeny","Například moje-stranka");return false;}
    const auto* user=users::current();
    if(!user)return false;
    const char* home=!strcmp(user->home,"/")?"":user->home;
    char path[vfs::PATH_MAX];
    if(project){
        ksnprintf(project,200,"%s/%s",home,name);
        int error=vfs::mkdir(project);
        if(error){d.note("Projekt se nepodařilo vytvořit",vfs::strerror(error));return false;}
        ksnprintf(path,sizeof(path),"%s/index.html",project);
    }else{
        ksnprintf(path,sizeof(path),"%s/%s.html",home,name);
    }
    if(!write_page(path,name,layout,theme,d)){
        if(project)vfs::unlink(project);
        return false;
    }
    if(!project)d.note("HTML a CSS uloženo",path);
    return true;
}
}

void guides::studio(const char*) {
    if(!console::desktop_enabled()){kprintf("Studio potrebuje plochu.\n");return;}
    Dialog d{"Enoa Studio","Další"};
    create_page(d,nullptr);
}

bool guides::studio_project(char (&path)[200]) {
    Dialog d{"Enoa Studio","Další"};
    const char* choices[]={"Nový projekt ze šablony","Otevřít existující projekt"};
    int choice=d.choose("Na čem chceš pracovat?",choices,2);
    if(choice<0)return false;
    if(choice==0)return create_page(d,path);
    char input[200];
    if(!d.field("Cesta ke složce projektu",input,sizeof(input)))return false;
    const auto* user=users::current();
    if(!user || !input[0] || !vfs::normalize(user->home,input,path,sizeof(path)))return false;
    for(const char* c=path;*c;++c){
        if(*c==' '){d.note("Studio vyžaduje cestu bez mezer",path);return false;}
    }
    vfs::Inode node;
    if(!vfs::lookup(path,node)||!node.dir){d.note("Složka nenalezena",path);return false;}
    return true;
}

void guides::install() {
    Dialog d{"EnoaOS Setup","Další / Next"};
    const char* langs[]={"Čeština","English"};
    int lang=d.choose("Jazyk instalátoru / Setup language",langs,2);
    if(lang<0)return;
    bool en=lang==1;d.next=en?"Continue":"Pokračovat";
    const char* keyboards[]={"CZ QWERTZ","US QWERTY"};
    int key=d.choose(en?"Keyboard layout":"Rozložení klávesnice",keyboards,2);
    if(key<0)return;
    installer::Target disks[8];int count=installer::find_targets(disks,8);
    if(!count){d.note(en?"No target disk":"Žádný cílový disk","SATA / NVMe");return;}
    char labels[8][96];const char* choices[8];
    for(int i=0;i<count;i++){
        ksnprintf(labels[i],sizeof(labels[i]),"%s  %lu MiB  %s %s",disks[i].disk->name,disks[i].disk->sectors>>11,
                  disks[i].has_enoaos?"EnoaOS":"",disks[i].has_enoaos?disks[i].version:disks[i].disk->model);
        choices[i]=labels[i];
    }
    int i=d.choose(en?"Destination disk":"Cílový disk",choices,count);
    if(i<0)return;
    auto& t=disks[i];
    bool clean=true;
    if(t.has_enoaos){
        const char* modes[]={en?"Upgrade and keep files":"Aktualizovat a zachovat soubory",en?"Erase disk":"Smazat celý disk"};
        if(sys_info::compare_versions(sys_info::version(),t.version)<0)
            d.note(en?"This ISO contains an older version":"Toto ISO obsahuje starší verzi",labels[i]);
        int mode=d.choose(en?"Existing installation":"Existující instalace",modes,2);
        if(mode<0)return;
        clean=mode==1;
    }
    if(clean && t.disk->logical_block>512){d.note(en?"Unsupported sector size":"Nepodporovaná velikost sektoru",labels[i]);return;}
    char title[100],confirm[32];
    ksnprintf(title,sizeof(title),clean?(en?"Erase %s? Type ERASE":"Smazat %s? Napiš SMAZAT"):(en?"Update %s? Type UPDATE":"Aktualizovat %s? Napiš ANO"),t.disk->name);
    if(!d.field(title,confirm,sizeof(confirm)) || strcmp(confirm,clean?(en?"ERASE":"SMAZAT"):(en?"UPDATE":"ANO")))return;
    d.draw(en?"Installing system files":"Instaluji systémové soubory",labels[i]);
    int err=clean?installer::install_clean(t.disk,en?"en":"cs",key?"us":"cz"):installer::upgrade(t.disk);
    d.note(err?(en?"Installation failed":"Instalace selhala"):(en?"Remove ISO and reboot":"Vyjmi ISO a restartuj"),err?vfs::strerror(err):labels[i]);
}

bool guides::local_account() {
    char lang[3]={};auto* f=vfs::open("/etc/setup.lang");
    if(!f)return false;
    auto n=vfs::read(f,lang,2);vfs::close(f);
    if(n!=2)return false;
    bool en=!strcmp(lang,"en");Dialog d{"EnoaOS",en?"Continue":"Pokračovat"};
    char name[users::NAME_MAX+1],pw[64],again[64];
    while(!users::configured()){
        if(!d.field(en?"Local account name":"Jméno místního účtu",name,sizeof(name)))continue;
        if(!users::valid_name(name)){d.note(en?"Invalid username":"Neplatné jméno","a-z, 0-9, _ - .");continue;}
        if(!d.field(en?"Password":"Heslo",pw,sizeof(pw),true))continue;
        if(strlen(pw)<4){d.note(en?"Password too short":"Příliš krátké heslo",en?"Minimum 4":"Minimum 4");continue;}
        if(!d.field(en?"Repeat password":"Zopakuj heslo",again,sizeof(again),true))continue;
        if(strcmp(pw,again)){d.note(en?"Passwords differ":"Hesla se liší","");continue;}
        int err=users::add(name,pw,true);
        memset(pw,0,sizeof(pw));memset(again,0,sizeof(again));
        if(err){d.note(en?"Cannot create account":"Účet nelze vytvořit",vfs::strerror(err));return false;}
    }
    return true;
}
