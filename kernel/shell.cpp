// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "sys/slots.h"
#include "sys/fs_policy.h"
#include "sys/trash.h"
#include "shell.h"
#include "../common/utf8.h"
#include "../common/network_pci.h"
#include "../common/i2c_hid.h"
#include "../common/profile.h"
#include "../common/app_layout.h"
#include "../common/elf_image.h"
#include "../common/pe_image.h"
#include "../common/pe_layout.h"
#include "../common/pe_imports.h"
#include "../common/assistant_intent.h"
#include "version.h"
#include "net/network.h"
#include "arch/x86_64/acpi.h"
#include "arch/x86_64/apic.h"
#include "arch/x86_64/cpu.h"
#include "drivers/block.h"
#include "drivers/console.h"
#include "drivers/audio.h"
#include "drivers/pci.h"
#include "fs/vfs.h"
#include "fs/fat32.h"
#include "fs/exfat.h"
#include "drivers/rtc.h"
#include "sys/users.h"
#include "sys/license.h"
#include "sys/activation.h"
#include "net/stream.h"
#include "sys/appearance.h"
#include "sys/installer.h"
#include "sys/guides.h"
#include "sys/studio.h"
#include "sys/security_scan.h"
#include "sys/security_defs.h"
#include "sys/security_session_store.h"
#include "sys/security_slots.h"
#include "sys/system.h"
#include "sys/updater.h"
#include "sys/update_channel.h"
#include "sys/update_report.h"
#include "drivers/xhci.h"
#include "arch/x86_64/percpu.h"
#include "lib/bkl.h"
#include "drivers/keyboard.h"
#include "lib/print.h"
#include "lib/string.h"
#include "lib/sync.h"
#include "mm/heap.h"
#include "mm/pmm.h"
#include "mm/vmm.h"
#include "panic.h"
#include "proc/process.h"
#include "proc/syscall.h"
#include "sched/sched.h"
#include "sched/timer.h"

namespace {

const enoa::BootInfo* boot;

constexpr int LINE_MAX = 320;   // long enough for a typed license key
char history[LINE_MAX];
char cwd[vfs::PATH_MAX] = "/";
char studio_project[vfs::PATH_MAX]{};
void cmd_studio(const char*);
void cmd_assistant(const char*);
void cmd_security(const char*);
void cmd_secscan(const char*);
void security_key(int);
char security_input[256]{};
utf8::Decoder security_decoder;
console::SecurityResult last_security_result=console::SecurityResult::NotScanned;
void assistant_key(int);
char assistant_input[160]{},assistant_reply[640]{};
bool assistant_confirm=false;
utf8::Decoder assistant_decoder;

void prompt() {
    const users::User* u = users::current();
    kset_color(u && u->admin ? color::GREEN : color::CYAN); kprintf("%s", u ? u->name : "?");
    kset_color(color::GREY);    kprintf("@");
    kset_color(color::BLUE);    kprintf("%s", users::hostname());
    kset_color(color::ORANGE);  kprintf(" %s", cwd);
    kset_color(color::WHITE);   kprintf(" > ");
}

// Resolves a path argument against cwd; surrounding "quotes" allow spaces.
bool resolve(const char* arg, char* out) {
    char tmp[vfs::PATH_MAX];
    size_t n = strlen(arg);
    if (n >= 2 && arg[0] == '"' && arg[n - 1] == '"' && n - 2 < sizeof(tmp)) {
        memcpy(tmp, arg + 1, n - 2); tmp[n - 2] = 0; arg = tmp;
    }
    if (!vfs::normalize(cwd, *arg ? arg : ".", out, vfs::PATH_MAX)) { kprintf("  prilis dlouha cesta\n"); return false; }
    return true;
}

void settings_window(const char* wallpaper_note = nullptr, bool saved = true) {
    const char* layout = keyboard::layout() == keyboard::Layout::CZ ? "CZ QWERTZ" : "US QWERTY";
    if (!saved) layout = "Zmeneno, ale neulozeno na disk";
    IrqGuard g;
    console::show_settings(layout, wallpaper_note ? wallpaper_note : appearance::current_theme(),
                           license::edition_name(license::current().edition), ENOA_VERSION " " ENOA_CODENAME);
}

// Aktualizace window: the same operations as the update command, with buttons
console::UpdateView update_view{};
void updates_refresh(const char* status = nullptr) {
    auto& v = update_view;
    v.busy = false; v.progress = 0;
    memset(v.installed, 0, sizeof v.installed);
    sys_info::installed_version("/", v.installed, sizeof v.installed);
    ksnprintf(v.track, sizeof v.track, "%s", update_channel::track());
    ksnprintf(v.policy, sizeof v.policy, "%s", update_channel::policy_name(update_channel::policy()));
    v.custom = update_channel::custom();
    v.report = update_report::enabled();
    v.admin = users::current() && users::current()->admin && !sys_info::live();
    const uint8_t* k = updater::signing_key();
    ksnprintf(v.key, sizeof v.key, "%02x%02x%02x%02x%s", k[0], k[1], k[2], k[3], updater::dev_key() ? " vývojový" : "");
    if (!update_channel::staged_version(v.staged, sizeof v.staged)) v.staged[0] = 0;
    const char* a = update_channel::available();
    ksnprintf(v.available, sizeof v.available, "%s", a ? a : "");
    if (status) ksnprintf(v.status, sizeof v.status, "%s", status);
    if (sys_info::live() && !status) ksnprintf(v.status, sizeof v.status, "Live režim: systém se aktualizuje přes install.");
}
void updates_show() { IrqGuard g; console::show_updates(update_view); }
void updates_window() { updates_refresh(); updates_show(); }

void updates_action(int action) {
    auto& v = update_view;
    if (action == console::UpdatesOpen) { updates_window(); return; }
    if (sys_info::live()) { updates_refresh("Live režim: systém se aktualizuje přes install."); updates_show(); return; }
    if (action != console::UpdatesCheck && !(users::current() && users::current()->admin)) {
        updates_refresh("Tuto akci může provést jen správce."); updates_show(); return;
    }
    if (action == console::UpdatesChannel) {
        const char* next = !strcmp(update_channel::track(), "stable") ? "beta" : !strcmp(update_channel::track(), "beta") ? "dev" : "stable";
        int e = update_channel::set_track(next);
        char msg[120];
        if (e) ksnprintf(msg, sizeof msg, "Kanál nelze změnit: %s", vfs::strerror(e));
        else ksnprintf(msg, sizeof msg, "Kanál: %s%s", next, !strcmp(next, "dev") ? " (vývojová sestavení, jen pro testy)" : !strcmp(next, "beta") ? " (zkušební verze)" : "");
        updates_refresh(msg); v.notes[0] = 0; updates_show();
        return;
    }
    update_channel::Release r;
    char msg[220];
    v.busy = true; ksnprintf(v.status, sizeof v.status, "%s", action == console::UpdatesCheck ? "Kontroluji kanál..." : "Kontroluji kanál před stažením...");
    updates_show();
    bool ok = update_channel::check(r, msg, sizeof msg);
    if (!ok || action == console::UpdatesCheck || !update_channel::is_newer(r)) {
        updates_refresh(msg);
        char warn[200];
        if (ok && action == console::UpdatesCheck && update_channel::recovery(warn, sizeof warn)) ksnprintf(v.notes, sizeof v.notes, "%s", warn);
        else ksnprintf(v.notes, sizeof v.notes, "%s", ok ? r.notes : "");
        updates_show();
        return;
    }
    ksnprintf(v.notes, sizeof v.notes, "%s", r.notes);
    ksnprintf(v.status, sizeof v.status, "Stahuji EnoaOS %s (%lu KiB)...", r.version, r.size >> 10);
    v.busy = true; v.progress = 1;
    updates_show();
    ok = update_channel::stage(r, msg, sizeof msg, [](uint64_t done, uint64_t total) {
        if (!total) return;
        unsigned p = unsigned(done * 100 / total);
        if (p == update_view.progress || (p % 5 && p != 100)) return;
        update_view.progress = p ? p : 1;
        updates_show();
    });
    char notes[200]; memcpy(notes, v.notes, sizeof notes);
    updates_refresh(ok ? "Staženo a ověřeno. Nainstaluje se při příštím startu (restart)." : msg);
    memcpy(v.notes, notes, sizeof notes);
    updates_show();
}

bool wallpaper_entry=false,wallpaper_login=false;
char wallpaper_path[vfs::PATH_MAX]{};
utf8::Decoder wallpaper_decoder;
void personalization_window(const char* msg=""){
    IrqGuard g;
    console::show_personalization(appearance::current_theme(),appearance::current_login_theme(),msg,wallpaper_entry?wallpaper_path:nullptr);
}
void wallpaper_input(int c){
    unsigned n=strlen(wallpaper_path);
    if(c==27){wallpaper_entry=false;wallpaper_decoder.reset();personalization_window();return;}
    if(c=='\n'){
        if(!n)return;
        char path[vfs::PATH_MAX];int e=resolve(wallpaper_path,path)?appearance::import_wallpaper(wallpaper_login,path):vfs::E_INVAL;
        wallpaper_entry=false;wallpaper_decoder.reset();
        personalization_window(e==vfs::E_INVAL?"Neplatný BMP nebo rozměry":e?vfs::strerror(e):"Tapeta uložena");
        return;
    }
    if(c==8){wallpaper_path[utf8::previous_start(wallpaper_path,n)]=0;wallpaper_decoder.reset();}
    else if(c>=32&&c<=255){
        uint32_t cp;if(!wallpaper_decoder.feed(uint8_t(c),cp)||cp<32||cp==127)return;
        char bytes[4];unsigned m=utf8::encode(cp,bytes);
        if(n+m>=sizeof wallpaper_path)return;
        memcpy(wallpaper_path+n,bytes,m);wallpaper_path[n+m]=0;
    }else return;
    personalization_window();
}
console::FileRow desktop_rows[console::DESKTOP_ITEMS_MAX];
unsigned desktop_row_count;
bool desktop_path(char* path) {
    const auto* u=users::current();
    return u && strcmp(u->home,"/") && vfs::normalize(u->home,"Desktop",path,vfs::PATH_MAX);
}
void refresh_desktop(){
    char path[vfs::PATH_MAX];
    desktop_row_count=0;
    if(desktop_path(path)){
        vfs::list(path,[](const vfs::DirEntry& e,void*){
            if(!strcmp(e.name,".")||!strcmp(e.name,".."))return true;
            if(desktop_row_count==console::DESKTOP_ITEMS_MAX)return false;
            auto& row=desktop_rows[desktop_row_count++];
            memcpy(row.name,e.name,sizeof(row.name));row.name[127]=0;row.dir=e.dir;
            return true;
        },nullptr);
    }
    // VFS traversal is complete before acquiring the framebuffer IRQ guard.
    IrqGuard g;console::set_desktop_items(desktop_rows,desktop_row_count);
}
console::FileRow browse_rows[128]; unsigned browse_count,browse_selected;
char browse_path[256]="/",browse_preview[2048],browse_message[96]="Enter otevrit | Backspace nahoru | Ctrl+R obnovit";
bool browse_editing=false;char browse_entry[64],browse_clipboard[256];
int browse_confirmation=0;char browse_delete_name[128],browse_delete_path[vfs::PATH_MAX];
bool browse_collect(const vfs::DirEntry& e,void*){
 if(!strcmp(e.name,".")||!strcmp(e.name,".."))return true;
 if(browse_count==128)return false;auto& row=browse_rows[browse_count++];
 memcpy(row.name,e.name,sizeof(row.name));row.name[127]=0;row.dir=e.dir;return true;
}
bool browse_special(const char* folder,bool descendants=false){
    const auto* u=users::current();char path[vfs::PATH_MAX];
    return u&&strcmp(u->home,"/")&&trash::join(u->home,folder,path)&&
        (trash::equal(path,browse_path)||(descendants&&trash::within(path,browse_path)));
}
void browse_paint(){
 const auto* u=users::current();
 bool profile_home=u&&strcmp(u->home,"/")&&!strcmp(browse_path,u->home);
 IrqGuard g;console::show_files(browse_path,browse_rows,browse_count,browse_selected,browse_preview,browse_message,browse_editing?browse_entry:nullptr,profile_home,browse_special("Trash"),browse_special("Temp",true));
}
void browse_refresh(){browse_editing=false;browse_confirmation=0;ksnprintf(browse_message,sizeof(browse_message),"Ctrl+O slozka | Ctrl+C kopie | Ctrl+V vlozit");browse_count=0;browse_selected=0;browse_preview[0]=0;
 if(!vfs::list(browse_path,browse_collect,nullptr)&&browse_count<128)memcpy(browse_message,"Slozku nelze precist",21);
 refresh_desktop();browse_paint();}
void cmd_files(const char* arg){
 if(!strcmp(arg,"icons")||!strcmp(arg,"list")){IrqGuard g;console::set_file_icon_view(!strcmp(arg,"icons"));}
 const auto* u=users::current();const char* path=u?u->home:"/";memcpy(browse_path,path,strlen(path)+1);browse_refresh();
 if(u&&strcmp(u->home,"/")&&(!*arg||!strcmp(arg,"home"))){
    console::FilesHome info{};
    for(unsigned i=0;i<profile::QUICK_COUNT;i++)
        for(unsigned j=0;j<browse_count;j++)if(browse_rows[j].dir&&!strcmp(browse_rows[j].name,profile::FOLDERS[i].name))info.folders|=1u<<i;
    if(auto* fs=vfs::root_fs()){info.total=fs->total_bytes();info.free=fs->free_bytes();}
    if(info.total)ksnprintf(info.capacity,sizeof(info.capacity),"%lu MiB volných z %lu MiB",info.free>>20,info.total>>20);
    else ksnprintf(info.capacity,sizeof(info.capacity),"Kapacita nedostupná");
    kprintf("  Files home: opening\n");
    IrqGuard g;console::show_files_home(info);
 }
}
bool browse_key(uint8_t c){
 if(browse_confirmation){
    if(c!='\n'&&c!=27)return true;
    int action=browse_confirmation;browse_confirmation=0;
    if(c==27){browse_refresh();return true;}
    const auto* u=users::current();int e=vfs::E_ACCES;
    if(u&&strcmp(u->home,"/")){
        if(action==console::FileTrash)e=trash::put(u->home,browse_delete_path);
        if(action==console::FileClear&&(browse_special("Trash")||browse_special("Temp")))e=trash::clear(u->home,browse_special("Trash"));
        if(action==console::FileDelete){
            if(browse_special("Trash"))e=trash::purge(u->home,browse_delete_name);
            else if(browse_special("Temp",true)&&trash::allowed(u->home,browse_delete_path))
                e=vfs::unlink(browse_delete_path);
        }
    }
    browse_refresh();
    ksnprintf(browse_message,sizeof(browse_message),e?"Operace selhala: %s":"Hotovo.",vfs::strerror(e));
    browse_paint();return true;
 }
 if(browse_editing){unsigned n=strlen(browse_entry);
 if(c==27){browse_editing=false;browse_paint();return true;}
 if(c=='\b'){if(n)browse_entry[n-1]=0;browse_paint();return true;}
 if(c=='\n'){char path[256];int e=vfs::E_INVAL;if(n&&strcmp(browse_entry,".")&&strcmp(browse_entry,"..")&&vfs::normalize(browse_path,browse_entry,path,sizeof(path)))e=vfs::mkdir(path);
 if(!e)browse_refresh();else{ksnprintf(browse_message,sizeof(browse_message),"Slozka: %s",vfs::strerror(e));browse_paint();}return true;}
 if(c>=32&&c<127&&c!='/'&&c!='\\'&&c!=':'&&c!='*'&&c!='?'&&c!='"'&&c!='<'&&c!='>'&&c!='|'&&n+1<sizeof(browse_entry)){browse_entry[n]=c;browse_entry[n+1]=0;browse_paint();}return true;
 }
 if(console::files_home_visible()){
    bool allowed=c==23||c==24||c==27||c=='\b'||c==18;
    for(const auto& folder:profile::FOLDERS)if(folder.key&&c==folder.key)allowed=true;
    if(!allowed)return true;
 }
 if(c==23){cmd_files("");return true;}
 if(c==24){memcpy(browse_path,"/",2);browse_refresh();return true;}
 for(const auto& folder: profile::FOLDERS) {
    if(!folder.key || c!=folder.key) continue;
    const auto* u=users::current();
    char path[vfs::PATH_MAX]; vfs::Inode node;
    if(!u || !strcmp(u->home,"/") || !vfs::normalize(u->home,folder.name,path,sizeof(path)) || !vfs::lookup(path,node) || !node.dir) {
        ksnprintf(browse_message,sizeof(browse_message),"Složka není dostupná: %s",folder.label);browse_paint();return true;
    }
    memcpy(browse_path,path,strlen(path)+1);browse_refresh();return true;
 }
 if(browse_special("Trash") && (c==15||c==22||c==3||c=='\n'))return true;
 if(c==15){browse_editing=true;browse_entry[0]=0;browse_paint();return true;}
 if(c==3){if(browse_selected<browse_count&&!browse_rows[browse_selected].dir&&vfs::normalize(browse_path,browse_rows[browse_selected].name,browse_clipboard,sizeof(browse_clipboard)))ksnprintf(browse_message,sizeof(browse_message),"Soubor pripraven ke kopirovani.");else browse_clipboard[0]=0;browse_paint();return true;}
 if(c==22){
 if(!browse_clipboard[0])return true;
 const char* name=browse_clipboard;for(const char* p=name;*p;p++)if(*p=='/')name=p+1;
 char target[256];vfs::Inode exists;
 if(!vfs::normalize(browse_path,name,target,sizeof(target)))return true;
 if(vfs::lookup(target,exists)){ksnprintf(browse_message,sizeof(browse_message),"Cil existuje. Nebyl prepsan.");browse_paint();return true;}
 auto* src=vfs::open(browse_clipboard);if(!src)return true;
 int error=0;auto* dst=vfs::open(target,vfs::O_WRITE|vfs::O_CREATE|vfs::O_EXCL,&error);
 if(dst){char bytes[4096];int64_t n;while((n=vfs::read(src,bytes,sizeof(bytes)))>0){if(vfs::write(dst,bytes,n)!=n){error=vfs::E_IO;break;}}if(n<0)error=vfs::E_IO;vfs::close(dst);}
 vfs::close(src);browse_refresh();ksnprintf(browse_message,sizeof(browse_message),error?"Kopie selhala: cil muze byt neuplny.":"Soubor zkopirovan.");browse_paint();return true;
 }

 if(c==27){IrqGuard g;console::minimize_focused();return true;}
 if(c==25){browse_selected=console::picked_file();browse_paint();return true;}
 if(c==18){browse_refresh();return true;}
 if(c==16||c==14){if(c==16&&browse_selected)browse_selected--;if(c==14&&browse_selected+1<browse_count)browse_selected++;browse_paint();return true;}
 if(c=='\b'){if(browse_preview[0]){browse_preview[0]=0;browse_paint();return true;}char path[256];if(vfs::normalize(browse_path,"..",path,sizeof(path))){memcpy(browse_path,path,strlen(path)+1);browse_refresh();}return true;}
 if(c=='\n'&&browse_selected<browse_count){char path[256];auto& row=browse_rows[browse_selected];if(!vfs::normalize(browse_path,row.name,path,sizeof(path)))return true;
 if(row.dir){memcpy(browse_path,path,strlen(path)+1);browse_refresh();return true;}
 auto* file=vfs::open(path);if(!file)return true;int64_t n=vfs::read(file,browse_preview,sizeof(browse_preview)-1);vfs::close(file);if(n<0)n=0;
 bool binary=false;for(int64_t i=0;i<n;i++)if((uint8_t)browse_preview[i]<32&&browse_preview[i]!='\n'&&browse_preview[i]!='\r'&&browse_preview[i]!='\t')binary=true;
 if(binary){browse_preview[0]=0;memcpy(browse_message,"Binarni soubor: bez textoveho nahledu",38);}else browse_preview[n]=0;browse_paint();return true;}
 return true;
}

void desktop_action(int action){
    if(action==console::FilesList){cmd_files("list");return;}
    if(action==console::TasksOpen){IrqGuard g;console::show_tasks();return;}
    if(action>=console::UpdatesCheck&&action<=console::UpdatesOpen){updates_action(action);return;}
    if(action==console::SecurityOpen){cmd_security("open");return;}
    if(action==console::SecurityScan){if(console::overlay()==console::Overlay::Security)security_key('\n');return;}
    if(action==console::AssistantOpen){{IrqGuard g;if(console::activate_window(console::Overlay::Assistant))return;}cmd_assistant("");return;}
    if(action==console::AssistantVersion||action==console::AssistantMemory||action==console::AssistantProject){
        if(console::overlay()==console::Overlay::Assistant)
            cmd_assistant(action==console::AssistantVersion?"verze":action==console::AssistantMemory?"pamet":"projekt");
        return;
    }
    if(action==console::DesktopPrograms||action==console::DesktopProgramData){
        const char* path=action==console::DesktopPrograms?app_layout::NATIVE:app_layout::DATA;
        vfs::Inode node;
        if(!vfs::lookup(path,node)||!node.dir)return;
        memcpy(browse_path,path,strlen(path)+1);browse_refresh();return;
    }
    if(action==console::FileClear){
        if(console::overlay()!=console::Overlay::Files||browse_editing||browse_confirmation||
           (!browse_special("Trash")&&!browse_special("Temp")))return;
        browse_confirmation=action;
        ksnprintf(browse_message,sizeof(browse_message),"Trvale vyčistit? Enter / Esc");browse_paint();return;
    }
    if(action==console::FileTrash||action==console::FileRestore||action==console::FileDelete){
        if(console::overlay()!=console::Overlay::Files||browse_selected>=browse_count||browse_editing||browse_confirmation)return;
        const auto* u=users::current();if(!u||!strcmp(u->home,"/"))return;
        const auto& row=browse_rows[browse_selected];
        if(action==console::FileRestore){
            if(!browse_special("Trash"))return;
            int e=trash::restore(u->home,row.name);
            browse_refresh();ksnprintf(browse_message,sizeof(browse_message),e?"Obnova selhala: %s":"Obnoveno.",vfs::strerror(e));browse_paint();return;
        }
        if(!trash::join(browse_path,row.name,browse_delete_path))return;
        if(action==console::FileTrash&&!trash::allowed(u->home,browse_delete_path)){
            ksnprintf(browse_message,sizeof(browse_message),"Do koše lze přesunout jen vlastní položky.");browse_paint();return;
        }
        if(action==console::FileDelete&&!browse_special("Trash")&&!browse_special("Temp",true))return;
        memcpy(browse_delete_name,row.name,sizeof(browse_delete_name));
        browse_confirmation=action;
        ksnprintf(browse_message,sizeof(browse_message),action==console::FileTrash?"Přesunout do koše? Enter / Esc":"Trvale odstranit? Enter / Esc");
        browse_paint();return;
    }
    if(action==console::DesktopTrash||action==console::DesktopTemp){
        const auto* u=users::current();char path[vfs::PATH_MAX];vfs::Inode node;
        if(!u||!strcmp(u->home,"/")||!trash::join(u->home,action==console::DesktopTrash?"Trash":"Temp",path)||!vfs::lookup(path,node)||!node.dir)return;
        memcpy(browse_path,path,strlen(path)+1);browse_refresh();return;
    }
    if(action==console::DesktopRefresh){refresh_desktop();return;}
    console::FileRow picked{};
    if(action==console::DesktopOpen){
        IrqGuard g;if(!console::take_desktop_item(picked))return;
    }
    char path[vfs::PATH_MAX];vfs::Inode node;
    if(!desktop_path(path)||!vfs::lookup(path,node)||!node.dir){refresh_desktop();return;}
    memcpy(browse_path,path,strlen(path)+1);
    browse_refresh();
    if(action==console::DesktopNewFolder){browse_key(15);return;}
    if(action==console::DesktopOpen){
        // Resolve against the freshly enumerated directory, not the stale icon.
        for(unsigned i=0;i<browse_count;i++)
            if(!strcmp(browse_rows[i].name,picked.name)&&browse_rows[i].dir==picked.dir){
                browse_selected=i;browse_key('\n');return;
            }
        ksnprintf(browse_message,sizeof(browse_message),"Položka již není dostupná.");
        browse_paint();
    }
}

web::Page page;
char web_url[web::url_size], address_bar[web::url_size], web_footer[320];
char back_stack[8][web::url_size];
unsigned back_count, page_scroll;
int active_link=-1;
bool address_focus,replace_address;

void web_paint() {
    IrqGuard guard;
    console::show_browser(address_bar,page.text,web_footer,address_focus,page_scroll);
}
void web_hint() {
    if(address_focus) ksnprintf(web_footer,sizeof(web_footer),"Zadej HTTP adresu  |  Enter otevřít  |  Esc zrušit");
    else if(active_link>=0) ksnprintf(web_footer,sizeof(web_footer),"Tab: další  |  Enter: %s",page.links[active_link]);
    else ksnprintf(web_footer,sizeof(web_footer),page.count?"Tab: vybrat odkaz  |  Ctrl+L: adresa":"Ctrl+L: adresa  |  šipky: posun  |  Backspace: zpět");
}
void navigate(const char* target,bool remember=true) {
    char next[web::url_size];
    ksnprintf(next,sizeof(next),"%s",target);
    if(remember && *web_url && strcmp(next,web_url)) {
        if(back_count==8) { memmove(back_stack,back_stack+1,7*sizeof(back_stack[0])); --back_count; }
        memcpy(back_stack[back_count++],web_url,strlen(web_url)+1);
    }
    memcpy(web_url,next,strlen(next)+1); memcpy(address_bar,next,strlen(next)+1);
    active_link=-1; page_scroll=0; address_focus=false; page.count=0;
    if(!strcmp(next,"enoa:sit")) network::describe(page.text,sizeof(page.text));
    else if(!strcmp(next,"enoa:start")) {
        ksnprintf(page.text,sizeof(page.text),"Enoa Web\n\nKlikni do adresního řádku nebo stiskni Ctrl+L.\n\nOtevřeš tu textové stránky přes HTTP. Na stránce s odkazy je procházej klávesou Tab a vybraný odkaz otevři Enterem.\n\nPřipojení najdeš pod ikonou sítě v horním panelu.");
    } else {
        ksnprintf(page.text,sizeof(page.text),"Načítám stránku…"); web_footer[0]=0; web_paint();
        network::fetch(web_url,page);
    }
    web_hint(); web_paint();
}
void cmd_web(const char* arg) {
    if(!console::desktop_enabled()) { kprintf("  Zapni plochu prikazem desktop.\n"); return; }
    if(*arg || !*web_url) navigate(*arg?arg:"enoa:start");
    else web_paint();
}
void cmd_net(const char*) {
    char details[256]; network::describe(details,sizeof(details)); kprintf("%s\n",details);
}
void cmd_http(const char* url) {
    // Separate storage keeps the open browser tab intact.
    static web::Page result;
    network::fetch(url,result); kprintf("%s\n",result.text);
}
void browser_key(uint8_t c) {
    if(c==7) { if(*address_bar) navigate(address_bar); return; }
    if(c==6) { if(back_count) navigate(back_stack[--back_count],false); return; }
    if(c==12) { address_focus=true;replace_address=true; }
    else if(c==27 && address_focus) { memcpy(address_bar,web_url,strlen(web_url)+1); address_focus=false; }
    else if(c==27) { IrqGuard g; console::minimize_focused(); return; }
    else if(address_focus) {
        size_t n=strlen(address_bar);
        if(c=='\n') { if(n) navigate(address_bar); return; }
        if(c=='\b' || (c>=33 && c<=126)) {
            if(replace_address) n=0;
            if(c=='\b') { if(n) --n; }
            else if(n+1<sizeof(address_bar)) address_bar[n++]=char(c);
            address_bar[n]=0;replace_address=false;
        }
    } else if(c==8) { if(back_count) navigate(back_stack[--back_count],false); return; }
    else if(c==18) { navigate(web_url,false); return; }
    else if(c==14) { if(console::browser_can_scroll()) ++page_scroll; }
    else if(c==16) { if(page_scroll) --page_scroll; }
    else if(c=='\t' && page.count) active_link=(active_link+1)%page.count;
    else if(c=='\n') { if(active_link>=0) navigate(page.links[active_link]); else navigate(web_url,false); return; }
    web_hint(); web_paint();
}

// 0 = ordinary shell input, 1 = handled by desktop, 2 = logout requested.
int desktop_input(int c) {
    if(c==27){IrqGuard g;if(console::dismiss_context_menu())return 1;}
    if(wallpaper_entry&&!console::personalization_open()){wallpaper_entry=false;wallpaper_decoder.reset();}
    if(wallpaper_entry&&c<256&&c!=4&&c!=20&&c!=30&&c!=31){wallpaper_input(c);return 1;}
    if(c>=256){desktop_action(c);return 1;}
    if(c==5){cmd_studio("");return 1;}
    if(c==11 && sys_info::live()){guides::install();return 1;}
    if(c==2){cmd_web("");return 1;}
    if(c==29){navigate("enoa:sit");return 1;}
    if(console::overlay()==console::Overlay::Browser && c!=20 && c!=4 && c!=31 && c!=30 && c!=28) {
        browser_key(c); return 1;
    }
    if(c==28){ {IrqGuard g; if(console::activate_window(console::Overlay::Files))return 1;} cmd_files("");return 1;}
    if(console::overlay()==console::Overlay::Files&&c!=20&&c!=31&&c!=30){browse_key(c);return 1;}
    if (c == 31) { IrqGuard g; console::toggle_start(); return 1; }
    if (c == 30) { settings_window(); return 1; }
    console::Overlay view = console::overlay();
    if(view==console::Overlay::Assistant&&c!=4&&c!=20){assistant_key(c);return 1;}
    if(view==console::Overlay::Security&&c!=4&&c!=20){security_key(c);return 1;}
    if (view == console::Overlay::None || c == 4 || c == 20) {assistant_confirm=false;return 0;}
    if(c==27&&console::personalization_open()){settings_window();return 1;}
    if (c == 27) { IrqGuard g; console::minimize_focused(); return 1; }
    unsigned index = console::selected_item();
    if(view==console::Overlay::Tasks)return 1;
    if(view==console::Overlay::Updates){if(c=='\n')updates_action(console::UpdatesCheck);return 1;}
    unsigned count = view == console::Overlay::Start ? (console::width()>=640&&console::height()>=500?10:9) : (console::personalization_open()?4:3);
    if (c == 16 || c == 14 || c == '\t') {
        IrqGuard g;
        console::select_item((index + (c == 16 ? count - 1 : 1)) % count);
        return 1;
    }
    if (c != '\n') return 1;
    if (view == console::Overlay::Start) {
        switch (index) {
        case 0: { IrqGuard g; console::show_terminal(true); return 1; }
        case 1: settings_window(); return 1;
        case 2: return 2;
        case 3: acpi::shutdown(); return 1;
        case 4: { {IrqGuard g; if(console::activate_window(console::Overlay::Files))return 1;} cmd_files(""); return 1; }
        case 5: cmd_web(""); return 1;
        case 6: cmd_assistant(""); return 1;
        case 7: cmd_studio(""); return 1;
        case 8: cmd_security("open"); return 1;
        case 9: {IrqGuard g;console::show_tasks();return 1;}
        }
    } else if(console::personalization_open()){
        bool login=index==1||index==3;
        if(login&&(!users::current()||!users::current()->admin)){personalization_window("Přihlášení: pouze správce");return 1;}
        if(!license::custom_wallpaper()){personalization_window("Vyžaduje edici Osobní");return 1;}
        if(index>=2){wallpaper_entry=true;wallpaper_login=login;wallpaper_path[0]=0;wallpaper_decoder.reset();personalization_window();return 1;}
        int n;auto* themes=appearance::themes(&n);int next=0;
        const char* current=login?appearance::current_login_theme():appearance::current_theme();
        for(int i=0;i<n;i++)if(!strcmp(current,themes[i].name))next=(i+1)%n;
        int e=login?appearance::set_login_theme(themes[next].name):appearance::set_theme(themes[next].name);
        personalization_window(e?vfs::strerror(e):"Tapeta uložena");
    } else if (index == 2) {
        updates_window();
    } else if (index == 0) {
        bool cz = keyboard::layout() != keyboard::Layout::CZ;
        keyboard::set_layout(cz ? keyboard::Layout::CZ : keyboard::Layout::US);
        fs_policy::Grant grant(fs_policy::SETTINGS);          // the settings window may store the layout
        int e = vfs::write_all("/etc/keymap", cz ? "cz" : "us", 2);
        settings_window(nullptr, !e);
    } else {kprintf("  Personalization: opening\n");personalization_window();}
    return 1;
}

int read_line(char* buf, int max, bool secret = false, bool desktop_controls = false) {
    int len = 0;
    utf8::Decoder input_decoder;
    for (;;) {
        console::draw_cursor(true);
        int event = desktop_controls?keyboard::get_event():(uint8_t)keyboard::getchar();
        console::draw_cursor(false);
        if(event>=256 && (!desktop_controls || !console::desktop_enabled()))continue;
        uint8_t c=(uint8_t)event;
        if (desktop_controls && console::desktop_enabled()) {
            int action = desktop_input(event);
            if (action == 2) { buf[0] = 0; return -1; }
            if (action == 1) continue;
            IrqGuard g;
            if (c == 4 || c == 27) { console::minimize_focused(); continue; } // Ctrl+D / Esc
            if (c == 20) { console::show_terminal(true); continue; }          // Ctrl+T
            // Typing on the desktop focuses the terminal and keeps the key.
            if (!console::terminal_visible()) {
                console::show_terminal(true);
                if (c == '\n') continue;
            }
        }
        if (c >= 0x80) {
            uint32_t codepoint;
            if (input_decoder.feed(c, codepoint)) {
                char encoded[5]; unsigned bytes = utf8::encode(codepoint, encoded);
                if (len + (int)bytes < max) {
                    memcpy(buf + len, encoded, bytes); len += bytes; encoded[bytes] = 0;
                    kprintf("%s", secret ? "*" : encoded);
                }
            }
            continue;
        }
        input_decoder.reset();
        if (c == '\n') { kprintf("\n"); buf[len] = 0; return len; }
        if (c == '\b') { if (len) { len = (int)utf8::previous_start(buf, len); kprintf("\b"); } continue; }
        if (c == 3)  { kprintf("^C\n"); buf[0] = 0; return 0; }                              // Ctrl+C
        if (c == 12 && !secret) { console::clear(); prompt(); buf[len] = 0; kprintf("%s", buf); continue; } // Ctrl+L
        if (c == '\t' && len == 0 && history[0] && !secret) {                                            // Tab = last command
            for (len = 0; history[len] && len < max - 1; len++) buf[len] = history[len];
            buf[len] = 0; kprintf("%s", buf); continue;
        }
        if (c >= 32 && c < 127 && len < max - 1) { buf[len++] = c; kprintf("%c", secret ? '*' : c); }
    }
}

const char* split(char* line) {
    char* p = line;
    while (*p && *p != ' ') p++;
    if (!*p) return p;
    *p++ = 0;
    while (*p == ' ') p++;
    return p;
}

uint64_t parse_u64(const char* s) {
    uint64_t v = 0; int base = 10;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) { base = 16; s += 2; }
    for (; *s; s++) {
        int d;
        if (*s >= '0' && *s <= '9') d = *s - '0';
        else if ((*s | 0x20) >= 'a' && (*s | 0x20) <= 'f' && base == 16) d = (*s | 0x20) - 'a' + 10;
        else break;
        v = v * base + d;
    }
    return v;
}

void err(const char* fmt, const char* a = "") { kset_color(color::RED); kprintf(fmt, a); kreset_color(); }

// ---------------------------------------------------------------- commands
void cmd_help(const char*);

void cmd_about(const char*) {
    kset_color(color::ORANGE); kprintf("EnoaOS %s \"%s\"", ENOA_VERSION, ENOA_CODENAME); kreset_color();
    kprintf(" - vyvojarsky OS od nuly, (c) EnoaSoft\n");
    kprintf("  bootloader : %s\n", boot->bootloader);
    kprintf("  kernel     : %lu KiB @ 0x%lx (phys 0x%lx)\n", boot->kernel_size / 1024, boot->kernel_virt, boot->kernel_phys);
    kprintf("  video      : %ux%u, %s\n", boot->fb.width, boot->fb.height, boot->fb.format == enoa::FB_RGBX ? "RGBX" : "BGRX");
    kprintf("  NX bit     : %s\n", vmm::nx_supported() ? "ano" : "ne");
    kprintf("  prepnuti   : %lu kontextu, %lu syscallu\n", sched::context_switches(), syscall::count());
}

void cmd_mem(const char*) {
    uint64_t total = pmm::total_bytes(), used = pmm::used_bytes(), free = pmm::free_bytes();
    kprintf("  fyzicka: celkem %lu MiB, pouzito %lu KiB, volne %lu MiB\n", total >> 20, used >> 10, free >> 20);
    int bar = 50, fill = total ? (int)(used * bar / total) : 0;
    if (used && !fill) fill = 1;
    kprintf("  [");
    kset_color(color::MAGENTA); for (int i = 0; i < fill; i++) kprintf("#");
    kset_color(color::GREY);    for (int i = fill; i < bar; i++) kprintf(".");
    kreset_color(); kprintf("]\n");
    auto h = heap::stats();
    kprintf("  heap   : namapovano %lu KiB, pouzito %lu B, volne %lu B, %lu bloku, %lu alokaci\n",
            h.mapped >> 10, h.used, h.free, h.blocks, h.allocations);
}

void cmd_perf(const char* arg){
    unsigned seconds=5;
    if(*arg){
        uint64_t n=parse_u64(arg);
        if(n<1||n>30){kprintf("  pouziti: perf [1..30]\n");return;}
        seconds=unsigned(n);
    }
    auto before=sched::cpu_sample();
    uint64_t switches=sched::context_switches(),start=timer::uptime_ms();
    uint64_t ram_start=pmm::used_bytes();
    sched::sleep_ms(seconds*1000u);
    auto after=sched::cpu_sample();
    uint64_t total=after.total-before.total,busy=after.busy-before.busy;
    unsigned pct=total?unsigned(busy*1000/total):0;
    kprintf("PERF ms=%lu cpu_samples=%lu busy_samples=%lu cpu_permille=%u ram_start_kib=%lu ram_used_kib=%lu ram_total_kib=%lu switches=%lu\n",
        timer::uptime_ms()-start,total,busy,pct,ram_start>>10,pmm::used_bytes()>>10,
        pmm::total_bytes()>>10,sched::context_switches()-switches);
}
void cmd_memmap(const char*) {
    static const char* names[] = {"?", "usable", "reserved", "acpi-reclaim", "acpi-nvs", "kernel"};
    auto* r = (const enoa::MemRegion*)boot->mem_regions;
    for (uint64_t i = 0; i < boot->mem_count; i++) {
        uint32_t t = r[i].type <= 5 ? r[i].type : 0;
        kset_color(t == enoa::MEM_USABLE ? color::GREEN : t == enoa::MEM_KERNEL ? color::ORANGE : color::GREY);
        kprintf("  %016lx - %016lx  %-12s %8lu KiB\n", r[i].base, r[i].base + r[i].length, names[t], r[i].length / 1024);
    }
    kreset_color();
}

void cmd_cpu(const char*) {
    uint32_t a, b, c, d;
    char vendor[13];
    cpu::cpuid(0, a, b, c, d);
    memcpy(vendor, &b, 4); memcpy(vendor + 4, &d, 4); memcpy(vendor + 8, &c, 4); vendor[12] = 0;
    char brand[49] = {0};
    cpu::cpuid(0x80000000, a, b, c, d);
    if (a >= 0x80000004) {
        for (uint32_t i = 0; i < 3; i++) {
            cpu::cpuid(0x80000002 + i, a, b, c, d);
            memcpy(brand + i * 16, &a, 4); memcpy(brand + i * 16 + 4, &b, 4);
            memcpy(brand + i * 16 + 8, &c, 4); memcpy(brand + i * 16 + 12, &d, 4);
        }
    }
    cpu::cpuid(1, a, b, c, d);
    kprintf("  vendor : %s\n  model  : %s\n", vendor, brand[0] ? brand : "(nezname)");
    kprintf("  jader: %d bezi z %u v ACPI, LAPIC timer %u tiku/ms\n", cpu_count, acpi::info().cpu_count,
            lapic::timer_ticks_per_ms());
    for (int i = 0; i < cpu_count; i++) {
        kprintf("  CPU %d  APIC %-3u %s  timer %lu, idle wakeups %lu, IPI %lu\n",
            i,cpus[i].apic_id,i?"AP ":"BSP",cpus[i].ticks,cpus[i].idle_ticks,cpus[i].wakeups);
    }
    kprintf("  zamek jadra: %lu cekani (perf 5: vzorkovane vytizeni CPU)\n", bkl::contention());
}

void print_power_registers(){
    const auto& p=acpi::info().fixed_power;
    kprintf("  ACPI fixed power: reset=%s sleep_control=%s sleep_status=%s pm_timer=%s timer_bits=%u (inventory only)\n",
        platform_acpi::register_state(p.reset.state),platform_acpi::register_state(p.sleep_control.state),
        platform_acpi::register_state(p.sleep_status.state),platform_acpi::register_state(p.pm_timer.state),p.timer_bits);
}
void cmd_power(const char* arg){
    print_power_registers();
    if(strcmp(arg,"timer")){
        kprintf("  power timer: read-only ACPI PM timer sample; battery and sleep unavailable\n");return;
    }
    const auto& p=acpi::info().fixed_power;
    if(p.pm_timer.state!=platform_acpi::RegState::Io||!p.timer_bits){
        kprintf("  ACPI PM timer: unsupported or absent I/O register\n");return;
    }
    uint16_t port=uint16_t(p.pm_timer.address);
    uint32_t first=cpu::inl(port);
    sched::sleep_ms(10);
    uint32_t last=cpu::inl(port);
    uint32_t delta=platform_acpi::timer_delta(first,last,p.timer_bits);
    if(!delta)kprintf("  ACPI PM timer: no progress (read-only)\n");
    else kprintf("  ACPI PM timer: advanced ticks=%u bits=%u (read-only)\n",delta,p.timer_bits);
}
void cmd_acpi(const char*) {
    auto& a = acpi::info();
    kprintf("  OEM %s, revize %u, LAPIC @ 0x%lx\n  tabulky:", a.oem, a.revision, a.lapic_phys);
    for (uint32_t i = 0; i < a.table_count; i++) kprintf(" %s", a.tables[i]);
    kprintf("\n  CPU APIC ID:");
    for (uint32_t i = 0; i < a.cpu_count; i++) kprintf(" %u", a.cpu_apic_ids[i]);
    kprintf("\n");
    for (uint32_t i = 0; i < a.ioapic_count; i++)
        kprintf("  IOAPIC id %u @ 0x%lx, GSI od %u\n", a.ioapics[i].id, a.ioapics[i].phys, a.ioapics[i].gsi_base);
    for (uint32_t i = 0; i < a.override_count; i++)
        kprintf("  override: IRQ %u -> GSI %u (flags 0x%x)\n", a.overrides[i].source, a.overrides[i].gsi, a.overrides[i].flags);
    kprintf("  ACPI vypnuti (S5): %s\n", a.has_s5&&!a.power.reduced() ? "legacy pattern found" : "unavailable");
    if(a.power.present){
        kprintf("  ACPI platform=%s profile=%u hw_reduced=%u low_power_s0=%u\n",
            platform_acpi::profile_name(a.power.profile),unsigned(a.power.profile),
            unsigned(a.power.reduced()),unsigned(a.power.low_power_s0()));
        if(a.power.boot_arch_known)
            kprintf("  ACPI boot_arch=0x%x i8042=%u cmos_rtc_absent=%u\n",
                unsigned(a.power.boot_arch),unsigned(bool(a.power.boot_arch&2)),unsigned(bool(a.power.boot_arch&32)));
        else kprintf("  ACPI boot_arch=unknown\n");
    }else kprintf("  ACPI platform=unknown (FADT unavailable)\n");
    print_power_registers();
    const auto& m=a.mcfg;
    if(m.state==platform_acpi::Mcfg::Valid){
        kprintf("  PCIe MCFG windows=%u (inventory only; ECAM access disabled)\n",m.count);
        for(unsigned i=0;i<m.count;i++){
            const auto& w=m.windows[i];
            kprintf("  PCIe segment=%u buses=%u-%u base=0x%lx\n",unsigned(w.segment),
                unsigned(w.first),unsigned(w.last),w.base);
        }
    }else kprintf("  PCIe MCFG=%s\n",m.state==platform_acpi::Mcfg::Invalid?"invalid":"absent");
}

void cmd_uptime(const char*) {
    uint64_t s = timer::uptime_ms() / 1000;
    kprintf("  %lu:%02lu:%02lu (%lu tiku)\n", s / 3600, (s / 60) % 60, s % 60, timer::ticks());
}

void cmd_alloc(const char* arg) {
    uint64_t n = *arg ? parse_u64(arg) : 16;
    if (!n || n > 65536) { kprintf("  pouziti: alloc N   (1..65536)\n"); return; }
    uint64_t before = pmm::free_bytes();
    uint64_t p = pmm::alloc_pages(n);
    if (!p) { err("  nedostatek pameti\n"); return; }
    auto* v = (uint64_t*)pmm::phys_to_virt(p);
    for (uint64_t i = 0; i < n * 512; i++) v[i] = i ^ 0xE70A;
    bool ok = true;
    for (uint64_t i = 0; i < n * 512; i++) if (v[i] != (i ^ 0xE70A)) { ok = false; break; }
    kprintf("  %lu stranek @ phys 0x%lx, volne -%lu KiB, zapis/cteni: ", n, p, (before - pmm::free_bytes()) / 1024);
    kset_color(ok ? color::GREEN : color::RED); kprintf(ok ? "OK\n" : "CHYBA\n"); kreset_color();
    pmm::free_pages(p, n);
}

void cmd_heaptest(const char*) {
    constexpr int N = 200;
    void* ptrs[N];
    uint64_t seed = timer::ticks() * 2654435761ULL + 1;
    auto rnd = [&]() { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return seed; };
    for (int round = 0; round < 20; round++) {
        for (int i = 0; i < N; i++) { size_t sz = rnd() % 4000 + 1; ptrs[i] = kmalloc(sz); memset(ptrs[i], i, sz); }
        for (int i = 0; i < N; i += 2) kfree(ptrs[i]);
        for (int i = 0; i < N; i += 2) ptrs[i] = kmalloc(rnd() % 9000 + 1);
        for (int i = 0; i < N; i++) kfree(ptrs[i]);
    }
    bool ok = heap::check();
    auto h = heap::stats();
    kprintf("  8000 alokaci/uvolneni, integrita: ");
    kset_color(ok ? color::GREEN : color::RED); kprintf(ok ? "OK" : "CHYBA"); kreset_color();
    kprintf(", %lu bloku po slouceni, %lu aktivnich alokaci\n", h.blocks, h.allocations);
}

void cmd_peek(const char* arg) {
    if (!*arg) { kprintf("  pouziti: peek 0xADRESA\n"); return; }
    uint64_t a = parse_u64(arg);
    if (!vmm::translate(vmm::kernel_space(), a)) { err("  adresa neni namapovana\n"); return; }
    kprintf("  [%016lx] = %016lx\n", a, *(volatile uint64_t*)a);
}

void print_thread(Thread* t, void*) {
    kset_color(t->state == ThreadState::Running ? color::GREEN : color::WHITE);
    char who[16] = "kernel";
    if (t->proc) ksnprintf(who, sizeof(who), "pid %d", t->proc->pid);
    kprintf("  %4lu  %-12s %-9s %-8s %8lu ms\n", t->id, t->name, sched::state_name(t->state), who,
            t->cpu_ticks * (1000 / timer::HZ));
}

void cmd_ps(const char*) {
    kset_color(color::GREY); kprintf("   TID  JMENO        STAV      VLASTNIK      CPU\n");
    sched::for_each(print_thread, nullptr);
    kreset_color();
}

void cmd_ls(const char* arg) {
    char path[vfs::PATH_MAX];
    if (!resolve(arg, path)) return;
    struct Ctx { int files, dirs; uint64_t bytes; } c{0, 0, 0};
    bool ok = vfs::list(path, [](const vfs::DirEntry& e, void* p) {
        auto* c = (Ctx*)p;
        if (e.dir) { kset_color(color::BLUE); kprintf("  %-28s", e.name); kset_color(color::GREY); kprintf("   <DIR>\n"); c->dirs++; }
        else { kset_color(color::WHITE); kprintf("  %-28s", e.name); kset_color(color::GREY); kprintf("%8lu B\n", e.size); c->files++; c->bytes += e.size; }
        return true;
    }, &c);
    kreset_color();
    if (!ok) { err("  adresar nenalezen: %s\n", path); return; }
    kset_color(color::GREY); kprintf("  %d souboru (%lu B), %d adresaru\n", c.files, c.bytes, c.dirs); kreset_color();
}

void cmd_cd(const char* arg) {
    char path[vfs::PATH_MAX];
    if (!resolve(*arg ? arg : "/", path)) return;
    vfs::Inode n;
    if (!vfs::lookup(path, n) || !n.dir) { err("  adresar nenalezen: %s\n", path); return; }
    memcpy(cwd, path, sizeof(cwd));
}

void cmd_cat(const char* arg) {
    if (!*arg) { kprintf("  pouziti: cat SOUBOR\n"); return; }
    char path[vfs::PATH_MAX];
    if (!resolve(arg, path)) return;
    vfs::File* f = vfs::open(path);
    if (!f) { err("  soubor nenalezen: %s\n", path); return; }
    char buf[513];
    int64_t n;
    bool binary = false;
    while ((n = vfs::read(f, buf, 512)) > 0) {
        for (int64_t i = 0; i < n; i++) {
            if (buf[i] == '\r') buf[i] = ' ';
            else if (!buf[i] || (buf[i] < 32 && buf[i] != '\n' && buf[i] != '\t')) { binary = true; break; }
        }
        if (binary) break;
        buf[n] = 0;
        kprintf("%s", buf);
    }
    if (binary) err("\n  [binarni soubor - vypis zastaven]\n");
    vfs::close(f);
}

void cmd_lspci(const char*) {
    for (int i = 0; i < pci::count(); i++) {
        auto& d = pci::get(i);
        kset_color(color::GREY);  kprintf("  %02x:%02x.%x  ", d.bus, d.slot, d.func);
        kset_color(color::CYAN);  kprintf("%04x:%04x  ", d.vendor, d.device);
        kreset_color();           kprintf("[%02x%02x] %s\n", d.class_code, d.subclass, pci::class_name(d.class_code, d.subclass));
    }
}

void cmd_disks(const char*) {
    for (int i = 0; i < block::count(); i++) {
        BlockDevice* d = block::get(i);
        uint64_t mib = d->sectors * 512 >> 20;
        if (d->parent) kprintf("    %-10s %6lu MiB  %s, od LBA %lu\n", d->name, mib, d->part_type, d->offset);
        else { kset_color(color::CYAN); kprintf("  %-12s", d->name); kreset_color(); kprintf("%6lu MiB  %s\n", mib, d->model); }
    }
    if (auto* fs = vfs::root_fs())
        kprintf("  / = %s (%s), %lu MiB, volne %lu MiB\n", vfs::root_source(), fs->type(), fs->total_bytes() >> 20, fs->free_bytes() >> 20);
}

// Explicit read-only mount of a native 4Kn NVMe partition. USB media is
// handled by xHCI hotplug; do not install a second mount for a USB device.
void cmd_mountro(const char* arg){
    const auto* u=users::current();
    if(!u||!u->admin){err("  mountro: jen administrator\n");return;}
    auto* d=*arg?block::find(arg):nullptr;
    if(!d||!d->parent||strncmp(d->parent->name,"nvme",4)||
       d->logical_block!=4096||d->write){
        err("  pouziti: mountro NVME-4KN-ODDIL\n");return;
    }
    char path[40];
    ksnprintf(path,sizeof(path),"/media/%s",d->name);
    vfs::Inode existing;
    if(vfs::lookup(path,existing)&&!existing.dir){err("  mountro: cesta neni adresar\n");return;}
    auto* fs=fat32::probe(d)?fat32::mount(d):exfat::probe(d)?exfat::mount(d):nullptr;
    if(!fs||fs->writable()){
        delete fs;err("  mountro: nepodporovany souborovy system\n");return;
    }
    fs_policy::Grant grant(fs_policy::MOUNTS);
    int e=installer::mkdir_p(path);
    if(e||!vfs::mount(path,fs,d->name)){
        delete fs;err("  mountro: pripojeni selhalo\n");return;
    }
    kprintf("  mountro: %s (%s) -> %s read-only\n",d->name,fs->type(),path);
}

void cmd_hwreport(const char*){
    kprintf("=== ENOA HARDWARE REPORT v1 ===\n");
    kprintf("version=%s firmware=UEFI boot=%s framebuffer=%ux%u bpp=%u nx=%u\n",
        ENOA_VERSION,boot->initrd_phys?"live":"installed",boot->fb.width,boot->fb.height,
        boot->fb.bpp,unsigned(vmm::nx_supported()));
    cmd_cpu("");cmd_mem("");cmd_acpi("");
    kprintf("PCI functions=%d omitted=%u\n",pci::count(),pci::omitted());
    for(int i=0;i<pci::count();i++){
        const auto& d=pci::get(i);
        kprintf("PCI %02x:%02x.%x %04x:%04x class=%02x:%02x:%02x rev=%02x\n",
            d.bus,d.slot,d.func,d.vendor,d.device,d.class_code,d.subclass,d.prog_if,d.revision);
    }
    unsigned ethernet=0,other_network=0,modern=0;
    for(int i=0;i<pci::count();i++){
        const auto& d=pci::get(i);
        auto kind=network_pci::kind(d.class_code,d.subclass);
        if(kind==network_pci::Kind::Other)continue;
        if(kind==network_pci::Kind::Ethernet)++ethernet;else ++other_network;
        const char* model=network_pci::modern_model(d.vendor,d.device,d.class_code,d.subclass);
        if(model){
            ++modern;
            kprintf("NET PCI %02x:%02x.%x %04x:%04x %s (inventory only; driver pending)\n",
                    d.bus,d.slot,d.func,d.vendor,d.device,model);
        }
    }
    kprintf("NET inventory: ethernet=%u other=%u modern_pending=%u\n",ethernet,other_network,modern);
    unsigned smbus=0,serial_other=0;
    for(int i=0;i<pci::count();i++){
        const auto& d=pci::get(i);
        auto kind=i2c_hid::bus_class(d.class_code,d.subclass);
        if(kind==i2c_hid::BusClass::Other)continue;
        if(kind==i2c_hid::BusClass::SmBus)++smbus;else ++serial_other;
        kprintf("SERIAL PCI %02x:%02x.%x %04x:%04x %s (inventory only)\n",
            d.bus,d.slot,d.func,d.vendor,d.device,
            kind==i2c_hid::BusClass::SmBus?"SMBus":"other serial bus");
    }
    kprintf("I2C inventory: smbus=%u serial_other=%u (HID devices not enumerated)\n",smbus,serial_other);
    unsigned express=0,msi=0,msix=0,pm=0,malformed=0;
    for(int i=0;i<pci::count();i++){
        const auto& d=pci::get(i);
        auto caps=pci::capabilities(d);
        if(caps.state==pci_caps::State::Malformed){++malformed;continue;}
        if(caps.state!=pci_caps::State::Valid)continue;
        if(caps.msi)++msi;
        if(caps.msix)++msix;
        if(caps.pm)++pm;
        if(caps.express){
            ++express;
            kprintf("PCIe %02x:%02x.%x cap_version=%u type=%u MSI=%u MSI-X=%u PM=%u\n",
                d.bus,d.slot,d.func,unsigned(caps.version),unsigned(caps.type),
                unsigned(bool(caps.msi)),unsigned(bool(caps.msix)),unsigned(bool(caps.pm)));
            if(caps.link_known)
                kprintf("  PCIe link speed_code=%u width=x%u max_speed_code=%u max_width=x%u\n",
                    unsigned(caps.speed),unsigned(caps.width),unsigned(caps.max_speed),unsigned(caps.max_width));
        }
    }
    kprintf("PCI capabilities: express=%u msi=%u msix=%u pm=%u malformed=%u (read-only)\n",
        express,msi,msix,pm,malformed);
    for(int i=0;i<block::count();i++){
        auto* d=block::get(i);
        if(d&&!d->parent)kprintf("DISK %s capacity_mib=%lu logical_sector=%u\n",d->name,
            d->sectors>>11,d->logical_block?d->logical_block:512);
    }
    kprintf("xHCI controllers=%d audio=%s\n",xhci::controllers(),audio::available()?"AC97 ready":"unsupported or absent");
    kprintf("HDA controllers=%u (detected only; driver pending)\n",audio::hda_count());
    kprintf("=== END ENOA HARDWARE REPORT ===\n");
}
void run_program(const char* line, bool background,bool experimental32=false,bool win32=false) {
    if (!*line) { kprintf("  pouziti: %s PROGRAM [argumenty]   (programy: ls /bin)\n", background ? "bg" : "run"); return; }
    char name[vfs::PATH_MAX];
    bool quoted=*line=='"';
    const char* first=line+(quoted?1:0);
    unsigned i=0;
    while(first[i]&&first[i]!=(quoted?'"':' ')&&i<sizeof(name)-1){name[i]=first[i];++i;}
    if(!i||(quoted&&first[i]!='"')||(!quoted&&first[i]&&first[i]!=' ')){
        err("  neplatny nazev programu\n");return;
    }
    name[i]=0;
    const char* args=first+i+(quoted?1:0);
    if(*args&&*args!=' '){err("  neplatny nazev programu\n");return;}
    while (*args == ' ') args++;
    char path[vfs::PATH_MAX];
    const char* prog = name;
    bool has_slash = false;
    for (const char* c = name; *c; c++) if (*c == '/') has_slash = true;
    if (has_slash) { if (!resolve(name, path)) return; prog = path; }
    const char* e = nullptr;
    Process* p = process::spawn(prog, args, cwd, background, &e,experimental32,win32);
    if (!p) { err("  nelze spustit: %s\n", e); return; }
    if (background) { kprintf("  [%d] %s bezi na pozadi\n", p->pid, p->name); return; }
    process::set_foreground(p);
    int code = process::wait(p);
    bool fullscreen = console::program_hid_cursor();   // killed editors leave their frame behind
    console::reset_attributes();
    if (code != 0 && fullscreen) console::clear();
    if (code == -130) kprintf("^C\n");
    kset_color(color::GREY); kprintf("  [%s skoncil s kodem %d]\n", name, code); kreset_color();
}

void cmd_studio(const char* arg){
    if(!strcmp(arg,"web")){guides::studio("");return;}
    char path[vfs::PATH_MAX]{};
    const auto* user=users::current();
    if(!*arg){
        if(!guides::studio_project(path))return;
    }else if(!strncmp(arg,"new ",4)){
        char type[12];unsigned n=0;const char* p=arg+4;
        while(p[n]&&p[n]!=' '&&n<sizeof(type)-1){type[n]=p[n];++n;}type[n]=0;
        studio::Kind kind;
        if(p[n]!=' '||!studio::parse_kind(type,kind)){err("  studio new c|lua|web|empty JMENO\n");return;}
        p+=n;while(*p==' ')++p;
        int e=studio::create(user,p,kind,path);
        if(e){err("  studio: %s\n",vfs::strerror(e));return;}
    }else{
        const char* id=!strncmp(arg,"open ",5)?arg+5:arg;
        vfs::Inode node;
        if(!studio::project_path(user,id,path)||!vfs::lookup(path,node)||!node.dir){
            err("  studio: projekt nenalezen (studio new c JMENO)\n");return;
        }
    }
    // User programs use the existing native ANSI editor, not a second editor
    // implementation inside the kernel. Keep last project for Assistant.
    if(strlen(path)>process::ARGS_MAX){err("  studio: cesta je prilis dlouha\n");return;}
    memcpy(studio_project,path,strlen(path)+1);
    char command[vfs::PATH_MAX+8];ksnprintf(command,sizeof(command),"code %s",path);
    {IrqGuard g;console::show_terminal(true);console::set_terminal_title("Enoa Studio IDE");}
    kprintf("  Studio: %s\n",path);
    run_program(command,false);
    {IrqGuard g;console::set_terminal_title("Enoa Terminal");}
}
void cmd_kill(const char* arg) {
    Process* p = process::find((int)parse_u64(arg));
    if (!p || p->exited) { err("  proces nenalezen\n"); return; }
    process::request_kill(p);
    kprintf("  signal odeslan procesu %d (%s)\n", p->pid, p->name);
}

bool path_arg(const char* arg, char* out, const char* usage) {
    if (!*arg) { kprintf("  pouziti: %s\n", usage); return false; }
    return resolve(arg, out);
}

void report(int e, const char* what, const char* path) {
    if (e) { kset_color(color::RED); kprintf("  %s %s: %s\n", what, path, vfs::strerror(e)); kreset_color(); }
}

void cmd_mkdir(const char* arg) {
    char p[vfs::PATH_MAX];
    if (path_arg(arg, p, "mkdir ADRESAR")) report(vfs::mkdir(p), "mkdir", p);
}

void cmd_rm(const char* arg) {
    char p[vfs::PATH_MAX];
    if (path_arg(arg, p, "rm SOUBOR|PRAZDNY_ADRESAR")) report(vfs::unlink(p), "rm", p);
}

void cmd_trash(const char* arg){
    char path[vfs::PATH_MAX];const auto* u=users::current();
    if(!u||!*arg||!resolve(arg,path)){kprintf("  pouziti: trash SOUBOR\n");return;}
    int e=trash::put(u->home,path);
    kprintf("  trash: %s\n",vfs::strerror(e));
}
void cmd_restore(const char* arg){
    const auto* u=users::current();
    int e=u&&*arg?trash::restore(u->home,arg):vfs::E_INVAL;
    kprintf("  restore: %s\n",vfs::strerror(e));
}
void cmd_purge(const char* arg){
    const auto* u=users::current();
    int e=u&&*arg?trash::purge(u->home,arg):vfs::E_INVAL;
    kprintf("  purge: %s\n",vfs::strerror(e));
}
void cmd_touch(const char* arg) {
    char p[vfs::PATH_MAX];
    if (!path_arg(arg, p, "touch SOUBOR")) return;
    int e = 0;
    vfs::File* f = vfs::open(p, vfs::O_WRITE | vfs::O_CREATE, &e);
    if (f) vfs::close(f); else report(e, "touch", p);
}

void cmd_cp(const char* arg) {
    char a[vfs::PATH_MAX], b[vfs::PATH_MAX], src[vfs::PATH_MAX], dst[vfs::PATH_MAX];
    int i = 0;
    while (arg[i] && arg[i] != ' ' && i < vfs::PATH_MAX - 1) { a[i] = arg[i]; i++; }
    a[i] = 0;
    const char* rest = arg + i; while (*rest == ' ') rest++;
    if (!a[0] || !*rest) { kprintf("  pouziti: cp ZDROJ CIL\n"); return; }
    memcpy(b, rest, strlen(rest) + 1);
    if (!resolve(a, src) || !resolve(b, dst)) return;
    vfs::Inode n;
    if (vfs::lookup(dst, n) && n.dir) {                      // copy into directory
        const char* base = src; for (const char* c = src; *c; c++) if (*c == '/') base = c + 1;
        char tmp[vfs::PATH_MAX]; ksnprintf(tmp, sizeof(tmp), "%s/%s", dst, base);
        memcpy(dst, tmp, sizeof(dst));
    }
    uint8_t* data; uint64_t size;
    if (!vfs::read_all(src, &data, &size)) { err("  cp: nelze cist %s\n", src); return; }
    int e = vfs::write_all(dst, data, size);
    kfree(data);
    if (e) report(e, "cp", dst); else kprintf("  %lu B -> %s\n", size, dst);
}

// echo TEXT [> FILE | >> FILE]
void cmd_echo(const char* arg) {
    const char* redir = nullptr;
    bool append = false;
    for (const char* c = arg; *c; c++) if (*c == '>') { redir = c; append = c[1] == '>'; break; }
    if (!redir) { kprintf("%s\n", arg); return; }
    char text[LINE_MAX]; int n = (int)(redir - arg);
    while (n > 0 && arg[n - 1] == ' ') n--;
    memcpy(text, arg, n); text[n++] = '\n';
    const char* file = redir + (append ? 2 : 1); while (*file == ' ') file++;
    char p[vfs::PATH_MAX];
    if (!path_arg(file, p, "echo TEXT > SOUBOR")) return;
    int e = 0;
    vfs::File* f = vfs::open(p, vfs::O_WRITE | vfs::O_CREATE | (append ? vfs::O_APPEND : vfs::O_TRUNC), &e);
    if (!f) { report(e, "echo", p); return; }
    int64_t w = vfs::write(f, text, n);
    vfs::close(f);
    if (w != n) report(w < 0 ? (int)w : vfs::E_IO, "echo", p);
}

void cmd_date(const char*) {
    auto t = rtc::now();
    static const char* months[] = {"", "ledna", "unora", "brezna", "dubna", "kvetna", "cervna", "cervence",
                                    "srpna", "zari", "rijna", "listopadu", "prosince"};
    kprintf("  %u. %s %u  %02u:%02u:%02u UTC   (unix %lu)\n", t.day, t.month <= 12 ? months[t.month] : "?", t.year,
            t.hour, t.minute, t.second, rtc::unix_time());
}

void cmd_whoami(const char*) {
    const users::User* u = users::current();
    kprintf("  %s (%s), domov %s\n", u->name, u->admin ? "admin" : "uzivatel", u->home);
}

bool ask_password(const char* prompt_text, char* out, int max) {
    kprintf("%s", prompt_text);
    if (read_line(out, max, true) <= 0) return false;
    return true;
}

bool new_password(char* out, int max) {
    char again[64];
    for (int tries = 0; tries < 3; tries++) {
        if (!ask_password("  nove heslo: ", out, max)) continue;
        if (strlen(out) < 4) { err("  heslo musi mit aspon 4 znaky\n"); continue; }
        if (!ask_password("  heslo znovu: ", again, sizeof(again))) continue;
        if (!strcmp(out, again)) return true;
        err("  hesla se neshoduji\n");
    }
    return false;
}

void cmd_passwd(const char*) {
    const users::User* u = users::current();
    char old[64], pw[64];
    if (!ask_password("  soucasne heslo: ", old, sizeof(old)) || !users::verify(u->name, old, nullptr)) { err("  spatne heslo\n"); return; }
    if (!new_password(pw, sizeof(pw))) return;
    int e = users::set_password(u->name, pw);
    if (e) report(e, "passwd", u->name); else kprintf("  heslo zmeneno\n");
}

void cmd_useradd(const char* arg) {
    if (!users::current()->admin) { err("  jen administrator muze pridavat uzivatele\n"); return; }
    if (!users::valid_name(arg)) { kprintf("  pouziti: useradd JMENO   (mala pismena, cisla, _ - .)\n"); return; }
    char pw[64];
    if (!new_password(pw, sizeof(pw))) return;
    int e = users::add(arg, pw, false);
    if (e) report(e, "useradd", arg); else kprintf("  uzivatel %s vytvoren, domov /Users/%s\n", arg, arg);
}

void cmd_users(const char*) {
    users::User list[32];
    int n = users::list(list, 32);
    for (int i = 0; i < n; i++) kprintf("  %-16s %-8s %s\n", list[i].name, list[i].admin ? "admin" : "user", list[i].home);
}

bool logout_requested;

// ---------------------------------------------------------------- licensing
void print_date(uint64_t unix_time) {
    uint64_t days = unix_time / 86400;
    // civil from days (Howard Hinnant)
    int64_t z = (int64_t)days + 719468, era = z / 146097;
    uint64_t doe = (uint64_t)(z - era * 146097);
    uint64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    uint64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    uint64_t d = doy - (153 * mp + 2) / 5 + 1, m = mp < 10 ? mp + 3 : mp - 9;
    int64_t y = (int64_t)yoe + era * 400 + (m <= 2);
    kprintf("%lu.%lu.%ld", d, m, y);
}

void online_activation_step() {
    const license::Info& li = license::current();
    if (!li.valid || li.activated) return;
    if (!net::online()) {
        kset_color(color::YELLOW);
        kprintf("  Online aktivace probehne automaticky po pripojeni k siti (lhuta %d dni).\n", li.grace_days);
        kreset_color();
        return;
    }
    kprintf("  Online aktivace (%s)...\n", activation::server_url());
    char msg[200];
    bool ok = activation::activate_online(msg, sizeof(msg));
    appearance::refresh_watermark();
    kset_color(ok ? color::GREEN : color::RED);
    kprintf("  %s\n", msg);
    kreset_color();
    if (!ok && license::current().edition != license::FREE)
        kprintf("  Licence zatim plati, aktivace se zkusi znovu automaticky (zbyva %d dni).\n", license::current().grace_days);
}

void show_license() {
    const license::Info& li = license::current();
    kprintf("  edice      : ");
    kset_color(li.edition == license::FREE ? color::ORANGE : color::GREEN);
    kprintf("EnoaOS %s\n", license::edition_name(li.edition)); kreset_color();
    if (li.valid) {
        kprintf("  drzitel    : %s\n  mist       : %u\n  vydano     : ", li.licensee, li.seats);
        print_date(li.issued);
        kprintf("\n  platnost   : ");
        if (li.expires) print_date(li.expires); else kprintf("neomezena");
        kprintf("\n  ID licence : %016lx\n", li.id);
        kprintf("  aktivace   : ");
        if (li.activated) {
            kset_color(color::GREEN); kprintf("online aktivovano"); kreset_color();
            kprintf(" (%u z %u mist, token do ", li.seats_used, li.seats);
            print_date(li.activated_until);
            kprintf(", obnovuje se automaticky)\n");
        } else if (li.edition != license::FREE) {
            kset_color(color::YELLOW);
            kprintf("ceka na online aktivaci - zbyva %d dni\n", li.grace_days);
            kreset_color();
        } else {
            kset_color(color::RED); kprintf("%s\n", li.problem ? li.problem : "neaktivovano"); kreset_color();
        }
        kprintf("  server     : %s\n", activation::server_url());
    } else if (li.installed) {
        kset_color(color::RED); kprintf("  ulozeny klic neplati: %s\n", li.problem); kreset_color();
    } else {
        kprintf("  licence    : zadna (Free)\n");
    }
    kprintf("  funkce     : tapety %s, komercni pouziti %s, balik EnoaSoft %s, vodoznak %s\n",
            license::custom_wallpaper() ? "ano" : "ne", license::commercial_use() ? "ano" : "ne",
            license::enoasoft_bundle() ? "ano" : "ne", license::watermark() ? "ano" : "ne");
    if (license::dev_key()) {
        kset_color(color::YELLOW);
        kprintf("  DEV KEY    : jadro je sestavene s verejnym vyvojovym klicem (keys/dev), jen pro testy\n");
        kreset_color();
    }
    if (li.edition == license::FREE && li.installed && li.valid)
        kprintf("  Aktivace   : license online   (vyzaduje pripojeni k internetu)\n");
    else if (li.edition == license::FREE)
        kprintf("  Aktivace   : license activate KLIC   nebo   license activate /cesta/k/souboru.lic\n");
}

void cmd_license(const char* arg) {
    char sub[16]; int i = 0;
    while (arg[i] && arg[i] != ' ' && i < 15) { sub[i] = arg[i]; i++; }
    sub[i] = 0;
    const char* rest = arg + i; while (*rest == ' ') rest++;

    if (!sub[0] || !strcmp(sub, "status")) { show_license(); return; }

    if (!strcmp(sub, "activate")) {
        if (!users::current()->admin) { err("  licenci muze aktivovat jen administrator\n"); return; }
        if (!*rest) { kprintf("  pouziti: license activate KLIC | /cesta/soubor.lic\n"); return; }
        char* text = nullptr;
        if (rest[0] == '/' || rest[0] == '.') {               // key stored in a file
            char path[vfs::PATH_MAX];
            if (!resolve(rest, path)) return;
            uint8_t* d; uint64_t n;
            if (!vfs::read_all(path, &d, &n)) { err("  soubor nenalezen: %s\n", path); return; }
            text = (char*)kmalloc(n + 1); memcpy(text, d, n); text[n] = 0; kfree(d);
        }
        license::Info parsed;
        int e = license::activate(text ? text : rest, &parsed);
        kfree(text);
        if (e) { err("  aktivace selhala: %s\n", parsed.problem ? parsed.problem : vfs::strerror(e)); return; }
        appearance::refresh_watermark();
        kset_color(color::GREEN);
        kprintf("  Licence EnoaOS %s pro %s je platna.\n", license::edition_name(parsed.edition), parsed.licensee);
        kreset_color();
        online_activation_step();
        return;
    }
    if (!strcmp(sub, "online")) {
        if (!users::current()->admin) { err("  jen administrator\n"); return; }
        if (!license::current().installed) { kprintf("  neni nainstalovana zadna licence\n"); return; }
        online_activation_step();
        return;
    }
    if (!strcmp(sub, "remove")) {
        if (!users::current()->admin) { err("  jen administrator\n"); return; }
        bool was_activated = license::current().activated;
        int e = license::deactivate();
        appearance::refresh_watermark();
        if (e) report(e, "license", "/etc/license");
        else {
            kprintf("  licence odebrana, system bezi jako Free\n");
            if (was_activated && !net::online()) kprintf("  (offline: misto na serveru se neuvolnilo, uvolni ho spravce licenci)\n");
        }
        return;
    }
    if (!strcmp(sub, "editions")) {
        kprintf("  %-10s %-8s %-8s %-10s %s\n", "edice", "vodoznak", "tapety", "komercne", "balik EnoaSoft");
        kprintf("  %-10s %-8s %-8s %-10s %s\n", "Free", "ano", "ne", "ne", "ne");
        kprintf("  %-10s %-8s %-8s %-10s %s\n", "Osobni", "ne", "ano", "ne", "ne");
        kprintf("  %-10s %-8s %-8s %-10s %s\n", "EnoaSoft", "ne", "ano", "ano", "ano");
        return;
    }
    kprintf("  pouziti: license [status | activate KLIC | online | remove | editions]\n");
}

void cmd_wallpaper(const char* arg) {
    int n; auto* t = appearance::themes(&n);
    if (!*arg) {
        for (int i = 0; i < n; i++) {
            bool cur = !strcmp(t[i].name, appearance::current_theme());
            kset_color(cur ? color::GREEN : color::CYAN); kprintf("  %c %-10s", cur ? '*' : ' ', t[i].name);
            kset_color(color::GREY); kprintf("%s\n", t[i].desc);
        }
        kreset_color();
        if (!license::custom_wallpaper())
            kprintf("  Vlastni tapeta vyzaduje edici Osobni nebo vyssi (prikaz license).\n");
        else kprintf("  pouziti: wallpaper JMENO\n");
        return;
    }
    int e = appearance::set_theme(arg);
    if (e == vfs::E_PERM) {
        kset_color(color::ORANGE);
        kprintf("  Tapetu lze zmenit od edice Osobni. Aktivuj licenci: license activate KLIC\n");
        kreset_color();
    } else if (e == vfs::E_NOENT) err("  neznama tapeta: %s (seznam: wallpaper)\n", arg);
    else if (e) report(e, "wallpaper", arg);
}

void cmd_security(const char* arg){
    if(!strcmp(arg,"open")||(!*arg&&console::desktop_enabled())){
        kprintf("  Enoa Security: opening desktop center\n");
        IrqGuard g;console::set_desktop(true);
        if(console::desktop_enabled()){console::show_security(last_security_result,security_input);return;}
    }
    if(*arg&&strcmp(arg,"status")&&strcmp(arg,"open")){
        kprintf("  Pouziti: security open|status | secscan SOUBOR\n");return;
    }
    kset_color(color::ORANGE);kprintf("  === Enoa Security ===\n");kreset_color();
    kprintf("  Rezim: manualni kontrola (read-only)\n");
    kprintf("  Signatury: 1 neskodna testovaci signatura SHA-512\n");
    kprintf("  Ochrana v realnem case: neni aktivni\n");
    kprintf("  Karantena: zatim neimplementovana\n");
    kprintf("  Kontrola souboru: secscan SOUBOR\n");
    kprintf("  Bez shody neznamena bezpecny soubor.\n");
}
void cmd_secscan(const char* arg){
    last_security_result=console::SecurityResult::Error;
    char path[vfs::PATH_MAX];vfs::Inode node;
    if(!*arg||!resolve(arg,path)||!vfs::lookup(path,node)||node.dir){
        err("  secscan: soubor nenalezen\n");return;
    }
    if(node.size>security_scan::MAX_SCAN){err("  secscan: preskoceno (limit 128 MiB)\n");return;}
    auto* file=vfs::open(path,vfs::O_READ);
    if(!file){err("  secscan: nelze cist\n");return;}
    auto* buf=(uint8_t*)kmalloc(4096);
    if(!buf){vfs::close(file);err("  secscan: nedostatek pameti\n");return;}
    auto result=security_scan::scan(file->node.size,buf,4096,
        [&](uint8_t* p,unsigned n){return vfs::read(file,p,n);},
        [](){sched::yield();});
    vfs::close(file);kfree(buf);
    if(result.verdict==security_scan::Verdict::TooLarge){err("  secscan: preskoceno (limit 128 MiB)\n");return;}
    if(result.verdict==security_scan::Verdict::ReadError){err("  secscan: nekompletni cteni\n");return;}
    last_security_result=result.verdict==security_scan::Verdict::TestMatch?console::SecurityResult::TestMatch:console::SecurityResult::NoKnownMatch;
    char hex[129];const char* digits="0123456789abcdef";
    for(unsigned i=0;i<64;i++){hex[i*2]=digits[result.digest[i]>>4];hex[i*2+1]=digits[result.digest[i]&15];}
    hex[128]=0;
    kprintf("  Enoa Security: %s (%lu bytes)\n",
        result.verdict==security_scan::Verdict::TestMatch?"TEST_SIGNATURE_MATCH":"NO_KNOWN_MATCH",result.bytes);
    kprintf("  SHA-512: %s\n",hex);
    kprintf("  Pouze testovaci signatura; zadna zaruka cistoty ani karantena.\n");
}
// Diagnostic only. The operator supplies a public key; this does NOT
// enroll a trust anchor, install definitions, or influence launch policy.
bool secdefs_token(const char*& p,char* out,unsigned cap){
    while(*p==' ')++p;
    unsigned n=0;
    bool quoted=*p=='"';
    if(quoted)++p;
    while(*p&&(quoted?*p!='"':*p!=' ')){
        if(n+1>=cap)return false;
        out[n++]=*p++;
    }
    if(quoted){if(*p!='"')return false;++p;if(*p&&*p!=' ')return false;}
    out[n]=0;
    return n!=0;
}
bool secdefs_read(const char* path,uint8_t* data,uint64_t size){
    auto* f=vfs::open(path,vfs::O_READ);
    if(!f)return false;
    bool ok=!f->node.dir&&f->node.size==size;
    uint64_t pos=0;
    while(ok&&pos<size){
        uint64_t want=size-pos;if(want>4096)want=4096;
        int64_t n=vfs::read(f,data+pos,want);
        if(n<=0||uint64_t(n)>want){ok=false;break;}
        pos+=uint64_t(n);
    }
    uint8_t tail;
    if(ok&&vfs::read(f,&tail,1)!=0)ok=false;
    vfs::close(f);return ok;
}
void cmd_secdefs(const char* arg){
    char mode[12],raw_key[vfs::PATH_MAX],raw_db[vfs::PATH_MAX],raw_file[vfs::PATH_MAX];
    char key_path[vfs::PATH_MAX],db_path[vfs::PATH_MAX],file_path[vfs::PATH_MAX];
    const char* p=arg;
    bool ok=secdefs_token(p,mode,sizeof mode);
    bool scan=ok&&!strcmp(mode,"scan");
    ok=ok&&(scan||!strcmp(mode,"verify"))&&secdefs_token(p,raw_key,sizeof raw_key)
       &&secdefs_token(p,raw_db,sizeof raw_db);
    if(ok&&scan)ok=secdefs_token(p,raw_file,sizeof raw_file);
    while(*p==' ')++p;
    if(!ok||*p){
        kprintf("  Pouziti: secdefs verify PUB DB | secdefs scan PUB DB SOUBOR\n");return;
    }
    if(!users::current()||!users::current()->admin){err("  secdefs: pouze administrator\n");return;}
    if(!resolve(raw_key,key_path)||!resolve(raw_db,db_path)||(scan&&!resolve(raw_file,file_path)))return;
    kprintf("  secdefs: LOCAL_DIAGNOSTIC (operator key, not system trust)\n");
    uint8_t key[32];
    if(!secdefs_read(key_path,key,sizeof key)){err("  secdefs: INVALID_KEY_FILE\n");return;}
    vfs::Inode node;
    if(!vfs::lookup(db_path,node)||node.dir||node.size<security_defs::HEADER+security_defs::SIGNATURE||
       node.size>security_defs::MAX_BYTES){err("  secdefs: INVALID_DATABASE_SIZE\n");return;}
    uint64_t size=node.size;
    auto* bytes=(uint8_t*)kmalloc(size);
    if(!bytes){err("  secdefs: MEMORY_ERROR\n");return;}
    if(!secdefs_read(db_path,bytes,size)){kfree(bytes);err("  secdefs: DATABASE_READ_ERROR\n");return;}
    security_defs::Verified db;
    auto status=security_defs::verify(bytes,size,key,0,db);
    if(status!=security_defs::Status::Valid){
        kfree(bytes);
        err(status==security_defs::Status::Signature?"  secdefs: INVALID_SIGNATURE\n":"  secdefs: INVALID_FORMAT\n");
        return;
    }
    kprintf("  secdefs: VERIFIED_LOCAL sequence=%lu entries=%u\n",db.sequence(),db.count());
    if(!scan){kfree(bytes);return;}
    auto* file=vfs::open(file_path,vfs::O_READ);
    if(!file||file->node.dir){if(file)vfs::close(file);kfree(bytes);err("  secdefs: FILE_READ_ERROR\n");return;}
    auto* buf=(uint8_t*)kmalloc(4096);
    if(!buf){vfs::close(file);kfree(bytes);err("  secdefs: MEMORY_ERROR\n");return;}
    auto result=security_defs::scan_verified(db,file->node.size,buf,4096,
        [&](uint8_t* data,unsigned n){return vfs::read(file,data,n);},[](){sched::yield();});
    vfs::close(file);kfree(buf);kfree(bytes);
    const char* verdict="UNAVAILABLE";
    switch(result.verdict){
    case security_defs::ScanVerdict::DefinitionMatch:verdict="DEFINITION_MATCH";break;
    case security_defs::ScanVerdict::TestMatch:verdict="TEST_SIGNATURE_MATCH";break;
    case security_defs::ScanVerdict::NoKnownMatch:verdict="NO_KNOWN_MATCH";break;
    case security_defs::ScanVerdict::ReadError:verdict="READ_ERROR";break;
    case security_defs::ScanVerdict::TooLarge:verdict="TOO_LARGE";break;
    default:break;
    }
    kprintf("  secdefs: %s (%lu bytes) sequence=%lu\n",verdict,result.file.bytes,result.definition_sequence);
    kprintf("  secdefs: diagnostic only; no system protection or file changes\n");
}

constexpr uint8_t pinned_security_key[32]={
#include "security_defs_pubkey.inc"
};
constinit security_defs::SessionStore session_definitions(pinned_security_key);

// Experimental boot-lifetime, serialized definition store. No trust
// enrollment from disk, no persistent rollback claim, no execution policy.
// Fixed protected /etc paths; neither is an enrolled trust anchor.
// Reading a damaged/missing slot is safe and never repairs or writes it.
security_defs::SlotBytes read_definition_slot(const char* path){
    vfs::Inode node;
    if(!vfs::lookup(path,node)||node.dir||node.size<security_defs::HEADER+security_defs::SIGNATURE||
       node.size>security_defs::MAX_BYTES)return {};
    auto* bytes=(uint8_t*)kmalloc(node.size);
    if(!bytes)return {};
    if(!secdefs_read(path,bytes,node.size)){kfree(bytes);return {};}
    return {bytes,size_t(node.size)};
}
void restore_definition_slots(){
    auto a=read_definition_slot("/etc/security-defs-a.bin");
    auto b=read_definition_slot("/etc/security-defs-b.bin");
    auto choice=security_defs::select_slots(a,b,pinned_security_key,session_definitions.sequence());
    using Choice=security_defs::SlotChoice;
    if(choice.choice==Choice::None)err("  secdb: NO_ELIGIBLE_SLOT\n");
    else if(choice.choice==Choice::Conflict)err("  secdb: SLOT_SEQUENCE_CONFLICT\n");
    else{
        auto selected=choice.choice==Choice::A?a:b;
        auto installed=session_definitions.install(selected.data,selected.size);
        if(installed==security_defs::InstallStatus::Installed||installed==security_defs::InstallStatus::Unchanged)
            kprintf("  secdb: RESTORED_VOLATILE slot=%s sequence=%lu entries=%u\n",choice.choice==Choice::A?"A":"B",session_definitions.sequence(),session_definitions.count());
        else err("  secdb: SLOT_INSTALL_REJECTED\n");
    }
    if(a.data)kfree(const_cast<uint8_t*>(a.data));
    if(b.data)kfree(const_cast<uint8_t*>(b.data));
}
// Stage only to a fixed protected path, preserving the newest valid
// on-disk copy. A lookup failure cannot authorize truncation: a missing
// target uses exclusive creation, and an unreadable existing file aborts.
bool probe_stage_slot(const char* path,security_defs::SlotBytes& bytes,bool& exists){
    vfs::Inode node;
    exists=vfs::lookup(path,node);
    if(!exists)return true;
    if(node.dir)return false;
    if(node.size<security_defs::HEADER+security_defs::SIGNATURE||node.size>security_defs::MAX_BYTES)
        return true; // recognized malformed size; no allocation
    bytes=read_definition_slot(path);
    return bytes.data!=nullptr;
}
struct DefinitionSlotOwner {
    security_defs::SlotBytes bytes{};
    ~DefinitionSlotOwner(){if(bytes.data)kfree(const_cast<uint8_t*>(bytes.data));}
};
void stage_definition_slot(const char* path){
    using namespace security_defs;
    DefinitionSlotOwner candidate,a,b,readback;
    candidate.bytes=read_definition_slot(path);
    if(!candidate.bytes.data){err("  secdb: CANDIDATE_READ_ERROR\n");return;}
    constexpr const char* A="/etc/security-defs-a.bin";
    constexpr const char* B="/etc/security-defs-b.bin";
    bool ae=false,be=false;
    if(!probe_stage_slot(A,a.bytes,ae)||!probe_stage_slot(B,b.bytes,be)){
        err("  secdb: SLOT_READ_ERROR\n");return;
    }
    auto plan=plan_stage(candidate.bytes,a.bytes,ae,b.bytes,be,pinned_security_key,session_definitions.sequence());
    if(plan.status!=StageStatus::Ready){
        const char* result="NO_SAFE_SLOT";
        switch(plan.status){
        case StageStatus::InvalidFormat:result="INVALID_FORMAT";break;
        case StageStatus::InvalidSignature:result="INVALID_SIGNATURE";break;
        case StageStatus::Rollback:result="NON_NEWER_SEQUENCE";break;
        case StageStatus::Conflict:result="SLOT_SEQUENCE_CONFLICT";break;
        default:break;
        }
        kprintf("  secdb: %s\n",result);return;
    }
    bool target_a=plan.target==SlotChoice::A;
    const char* target=target_a?A:B;
    bool existed=target_a?ae:be;
    int64_t written=-1;
    {
        fs_policy::Grant grant(fs_policy::SYSTEM);
        uint32_t flags=vfs::O_WRITE|(existed?vfs::O_TRUNC:(vfs::O_CREATE|vfs::O_EXCL));
        auto* file=vfs::open(target,flags);
        if(file){
            written=vfs::write(file,candidate.bytes.data,candidate.bytes.size);
            vfs::close(file);
        }
    }
    if(written!=int64_t(candidate.bytes.size)){err("  secdb: SLOT_WRITE_ERROR (active state unchanged)\n");return;}
    readback.bytes=read_definition_slot(target);
    if(!same_bytes(candidate.bytes,readback.bytes)){
        err("  secdb: SLOT_READBACK_ERROR (active state unchanged)\n");return;
    }
    auto installed=session_definitions.install(readback.bytes.data,readback.bytes.size);
    if(installed!=InstallStatus::Installed){
        err("  secdb: SLOT_INSTALL_REJECTED\n");return;
    }
    kprintf("  secdb: STAGED_READBACK_OK slot=%s sequence=%lu entries=%u\n",target_a?"A":"B",session_definitions.sequence(),session_definitions.count());
    kprintf("  secdb: experimental disk copy; power-loss durability not guaranteed\n");
}
void cmd_secdb(const char* arg){
    char mode[12],path[vfs::PATH_MAX];
    const char* p=arg;
    if(!secdefs_token(p,mode,sizeof mode)){kprintf("  Pouziti: secdb status|restore|load DB|stage DB|scan SOUBOR\n");return;}
    while(*p==' ')++p;
    if(!strcmp(mode,"status")&&!*p){
        if(!session_definitions.enabled())kprintf("  secdb: DISABLED (no build-time key)\n");
        else kprintf("  secdb: EXPERIMENTAL_VOLATILE sequence=%lu entries=%u\n",session_definitions.sequence(),session_definitions.count());
        return;
    }
    if(!strcmp(mode,"restore")&&!*p){
        if(!users::current()||!users::current()->admin){err("  secdb: pouze administrator\n");return;}
        if(!session_definitions.enabled()){err("  secdb: DISABLED (no build-time key)\n");return;}
        restore_definition_slots();return;
    }
    bool load=!strcmp(mode,"load"),scan=!strcmp(mode,"scan"),stage=!strcmp(mode,"stage");
    if((!load&&!scan&&!stage)||!*p){err("  secdb: INVALID_ARGUMENT\n");return;}
    if(!users::current()||!users::current()->admin){err("  secdb: pouze administrator\n");return;}
    if(!session_definitions.enabled()){err("  secdb: DISABLED (no build-time key)\n");return;}
    if(!resolve(p,path))return;
    if(stage){stage_definition_slot(path);return;}
    if(load){
        vfs::Inode node;
        if(!vfs::lookup(path,node)||node.dir||node.size<security_defs::HEADER+security_defs::SIGNATURE||
           node.size>security_defs::MAX_BYTES){err("  secdb: INVALID_DATABASE_SIZE\n");return;}
        uint64_t size=node.size;
        auto* bytes=(uint8_t*)kmalloc(size);
        if(!bytes){err("  secdb: MEMORY_ERROR\n");return;}
        if(!secdefs_read(path,bytes,size)){kfree(bytes);err("  secdb: DATABASE_READ_ERROR\n");return;}
        auto result=session_definitions.install(bytes,size);
        kfree(bytes);
        const char* verdict="DISABLED";
        switch(result){
        case security_defs::InstallStatus::Installed:verdict="INSTALLED_VOLATILE";break;
        case security_defs::InstallStatus::Unchanged:verdict="UNCHANGED";break;
        case security_defs::InstallStatus::Format:verdict="INVALID_FORMAT";break;
        case security_defs::InstallStatus::Signature:verdict="INVALID_SIGNATURE";break;
        case security_defs::InstallStatus::Rollback:verdict="ROLLBACK_REJECTED";break;
        case security_defs::InstallStatus::Conflict:verdict="SEQUENCE_CONFLICT";break;
        default:break;
        }
        kprintf("  secdb: %s sequence=%lu entries=%u\n",verdict,session_definitions.sequence(),session_definitions.count());
        return;
    }
    if(!session_definitions.count()){err("  secdb: UNAVAILABLE\n");return;}
    auto* file=vfs::open(path,vfs::O_READ);
    if(!file||file->node.dir){if(file)vfs::close(file);err("  secdb: FILE_READ_ERROR\n");return;}
    auto* scratch=(uint8_t*)kmalloc(4096);
    if(!scratch){vfs::close(file);err("  secdb: MEMORY_ERROR\n");return;}
    auto result=session_definitions.scan(file->node.size,scratch,4096,
        [&](uint8_t* data,unsigned n){return vfs::read(file,data,n);},[](){sched::yield();});
    vfs::close(file);kfree(scratch);
    const char* verdict="UNAVAILABLE";
    switch(result.verdict){
    case security_defs::ScanVerdict::DefinitionMatch:verdict="DEFINITION_MATCH";break;
    case security_defs::ScanVerdict::TestMatch:verdict="TEST_SIGNATURE_MATCH";break;
    case security_defs::ScanVerdict::NoKnownMatch:verdict="NO_KNOWN_MATCH";break;
    case security_defs::ScanVerdict::ReadError:verdict="READ_ERROR";break;
    case security_defs::ScanVerdict::TooLarge:verdict="TOO_LARGE";break;
    default:break;
    }
    kprintf("  secdb: %s (%lu bytes) sequence=%lu\n",verdict,result.file.bytes,result.definition_sequence);
    kprintf("  secdb: experimental manual scan only; no file changes or launch blocking\n");
}

void security_key(int c){
    unsigned n=strlen(security_input);
    if(c==27){security_decoder.reset();IrqGuard g;console::minimize_focused();return;}
    if(c=='\n'){
        if(!n)return;
        {IrqGuard g;console::show_security(console::SecurityResult::Scanning,security_input);}
        // Scan runs in the shell context, never under the framebuffer IRQ guard.
        cmd_secscan(security_input);
        {IrqGuard g;console::show_security(last_security_result,security_input);}
        return;
    }
    if(c==8){security_input[utf8::previous_start(security_input,n)]=0;security_decoder.reset();}
    else{
        if(c<32||c>255)return;
        uint32_t cp;if(!security_decoder.feed(uint8_t(c),cp)||cp<32||cp==127)return;
        char bytes[4];unsigned m=utf8::encode(cp,bytes);
        if(n+m>=sizeof security_input)return;
        memcpy(security_input+n,bytes,m);security_input[n+m]=0;
    }
    IrqGuard g;console::show_security(last_security_result,security_input);
}
void cmd_peimports(const char* arg){
    char path[vfs::PATH_MAX];vfs::Inode node;
    if(!*arg||!resolve(arg,path)||!vfs::lookup(path,node)||node.dir||node.size>16*1024*1024){
        err("  peimports: soubor nenalezen nebo vetsi nez 16 MiB\n");return;
    }
    uint8_t* bytes;uint64_t size;
    if(!vfs::read_all(path,&bytes,&size)){err("  peimports: nelze cist\n");return;}
    unsigned count=0,shown=0;const char* reason=nullptr;
    bool ok=pe_imports::scan(bytes,size,[&](const pe_imports::Symbol& symbol){
        if(shown>=256)return;
        ++shown;
        if(symbol.by_ordinal)kprintf("  Import: %s!#%u | IAT RVA 0x%x\n",symbol.dll,unsigned(symbol.ordinal),symbol.iat_rva);
        else kprintf("  Import: %s!%s | IAT RVA 0x%x\n",symbol.dll,symbol.name,symbol.iat_rva);
    },count,&reason);
    kfree(bytes);
    if(ok)kprintf("  EWCL imports: %u symbols, %u shown (inspection only)\n",count,shown);
    else kprintf("  peimports: %s\n",reason?reason:"chyba importu");
}
void cmd_pecheck(const char* arg){
    bool move=!strncmp(arg,"move ",5);
    if(move)arg+=5;
    char path[vfs::PATH_MAX];vfs::Inode node;
    if(!*arg||!resolve(arg,path)||!vfs::lookup(path,node)||node.dir||node.size>16*1024*1024){
        err("  pecheck: soubor nenalezen nebo vetsi nez 16 MiB\n");return;
    }
    uint8_t* bytes;uint64_t size;
    if(!vfs::read_all(path,&bytes,&size)){err("  pecheck: nelze cist\n");return;}
    uint64_t before=pmm::used_bytes();
    auto* as=vmm::create_user_space();
    if(!as){kfree(bytes);err("  pecheck: nedostatek pameti\n");return;}
    pe_layout::Result result;const char* reason=nullptr;
    // Never activate this address space or schedule a thread. All pages are
    // NX during diagnostics, even if a future runtime would mark code RX.
    bool ok=pe_layout::build(bytes,size,move,[&](uint64_t va,uint32_t flags,const uint8_t* src,unsigned n){
        if(vmm::translate(as,va))return false;
        uint64_t page=pmm::alloc_page();
        if(!page)return false;
        if(n)memcpy(pmm::phys_to_virt(page),src,n);
        if(!vmm::map(as,va,page,vmm::USER|vmm::NX|((flags&pe_layout::W)?vmm::WRITE:0))){
            pmm::free_page(page);return false;
        }
        return true;
    },[&](uint64_t va,unsigned word,uint64_t value){
        uint64_t phys=vmm::translate(as,va);
        if(!phys)return false;
        auto* p=(uint8_t*)pmm::phys_to_virt(phys);
        for(unsigned i=0;i<word;i++)p[i]=uint8_t(value>>(8*i));
        return true;
    },result,&reason);
    vmm::destroy_user_space(as);
    uint64_t after=pmm::used_bytes();
    kfree(bytes);
    if(ok)kprintf("  EWCL map OK: base=0x%lx entry=0x%lx pages=%u relocations=%u (not executed)\n",
        result.base,result.entry,result.pages,result.patches);
    else kprintf("  pecheck: %s\n",reason?reason:"chyba mapovani");
    kprintf("  EWCL diagnostic PMM before=%lu after=%lu\n",before,after);
}
void cmd_exeinfo(const char* arg){
    char path[vfs::PATH_MAX];vfs::Inode node;
    if(!*arg||!resolve(arg,path)){kprintf("  pouziti: exeinfo SOUBOR\n");return;}
    if(!vfs::lookup(path,node)||node.dir||node.size>16*1024*1024){
        err("  exeinfo: soubor nenalezen nebo vetsi nez 16 MiB\n");return;
    }
    uint8_t* bytes;uint64_t size;
    if(!vfs::read_all(path,&bytes,&size)){err("  exeinfo: nelze cist\n");return;}
    const char* reason=nullptr;
    if(size>=2&&bytes[0]=='M'&&bytes[1]=='Z'){
        pe_image::Image image;
        if(pe_image::validate(bytes,size,image,&reason)){
            kprintf("  Windows %s | %s | sekce %u | subsystem %u\n",
                image.abi==pe_image::Abi::I386?"PE32":"PE32+",image.abi==pe_image::Abi::I386?"i386":"x86-64",
                unsigned(image.count),unsigned(image.subsystem));
            kprintf("  Image base: 0x%lx | entry RVA: 0x%x | velikost obrazu: %u B\n",
                image.base,image.entry,image.image_size);
            unsigned count=0;
            bool complete=pe_image::import_names(bytes,size,image,[&](const char* dll){
                kprintf("  Import DLL: %s\n",dll);++count;
            });
            kprintf("  PE imports: %u DLL (%s)\n",count,complete?"static inventory":"incomplete or unsupported");
            kprintf("  Pouze inspekce, Windows runtime zatim neni podporovan.\n");
        }else kprintf("  exeinfo: %s\n",reason);
    }else{
        elf_image::Image image;
        if(elf_image::validate(bytes,size,image,&reason)){
            kprintf("  %s | %s | entry 0x%lx\n",
                image.abi==elf_image::Abi::I386?"ELF32":"ELF64",
                image.abi==elf_image::Abi::I386?"i386":"x86-64",image.entry);
            kprintf("  Format overen; kompatibilita ABI neni zarucena.\n");
        }else kprintf("  exeinfo: %s\n",reason);
    }
    kfree(bytes);
}
void cmd_appinstall(const char* arg){
    const auto* user=users::current();
    if(!user||!user->admin){err("  jen administrator\n");return;}
    char id[25];unsigned i=0;
    while(arg[i]&&arg[i]!=' '&&i<sizeof(id)-1){id[i]=arg[i];++i;}
    id[i]=0;
    if(arg[i]!=' '||!app_layout::valid_id(id)){kprintf("  pouziti: appinstall JMENO SOUBOR\n");return;}
    const char* source=arg+i;while(*source==' ')++source;
    char path[vfs::PATH_MAX];
    if(!*source||!resolve(source,path))return;
    bool x86=false;
    int e=bundles::install_local(id,path,&x86);
    if(e)report(e,"appinstall",id);
    else kprintf("  appinstall: %s/%s/%s\n",x86?app_layout::X86:app_layout::NATIVE,id,id);
}
void cmd_apps(const char*){
    kprintf("  Nativni aplikace: %s\n",app_layout::NATIVE);
    vfs::list(app_layout::NATIVE,[](const vfs::DirEntry& e,void*){
        if(e.dir&&strcmp(e.name,".")&&strcmp(e.name,".."))kprintf("    %s\n",e.name);
        return true;
    },nullptr);
    kprintf("  Systemove nastroje: /bin (ls /bin)\n");
    kprintf("  Nativni x86 aplikace (run32): %s\n",app_layout::X86);
    vfs::list(app_layout::X86,[](const vfs::DirEntry& e,void*){
        if(e.dir&&strcmp(e.name,".")&&strcmp(e.name,".."))kprintf("    %s\n",e.name);
        return true;
    },nullptr);
    kprintf("  Stare aplikace: /apps\n");
}
void cmd_bundles(const char* arg) {
    bundles::Bundle list[16];
    int n = bundles::list(list, 16);
    if (!strncmp(arg, "install", 7)) {
        const char* name = arg + 7; while (*name == ' ') name++;
        if (!*name) { kprintf("  pouziti: bundles install JMENO\n"); return; }
        if (!users::current()->admin) { err("  jen administrator\n"); return; }
        int e = bundles::install(name);
        if (e == vfs::E_PERM) { kset_color(color::ORANGE); kprintf("  balik %s vyzaduje edici EnoaSoft\n", name); kreset_color(); }
        else if (e) report(e, "bundles install", name);
        else kprintf("  balik %s nainstalovan do %s/%s\n",name,app_layout::NATIVE,name);
        return;
    }
    if (!n) { kprintf("  zadne baliky v /system/bundles\n"); return; }
    for (int i = 0; i < n; i++) {
        kset_color(list[i].installed ? color::GREEN : color::CYAN); kprintf("  %-12s", list[i].name);
        kset_color(color::GREY);
        kprintf("%s", list[i].installed ? "nainstalovano" : (list[i].allowed ? "k instalaci: bundles install " : "vyzaduje edici "));
        if (!list[i].installed) kprintf("%s", list[i].allowed ? list[i].name : list[i].requires_edition);
        kprintf("\n");
    }
    kreset_color();
}

// ---------------------------------------------------------------- installer
void cmd_install(const char* arg) {
    if (!sys_info::live()) { err("  install funguje jen po spusteni z instalacniho ISO (pro aktualizaci: update)\n"); return; }
    if(console::desktop_enabled() && strcmp(arg,"text")){guides::install();return;}
    installer::Target t[8];
    int n = installer::find_targets(t, 8);
    if (!n) { err("  nenalezen zadny SATA ani NVMe disk - ve VirtualBoxu pridej pevny disk na radic SATA\n"); return; }
    kset_color(color::ORANGE); kprintf("\n  Instalace EnoaOS %s\n\n", sys_info::version()); kreset_color();
    for (int i = 0; i < n; i++) {
        kprintf("  %d) %-8s %8lu MiB  %s", i + 1, t[i].disk->name, t[i].disk->sectors >> 11, t[i].disk->model);
        if (t[i].has_enoaos) { kset_color(color::CYAN); kprintf("   [EnoaOS %s]", t[i].version); kreset_color(); }
        kprintf("\n");
    }
    char in[16];
    kprintf("\n  Cilovy disk (1-%d, Enter = zrusit): ", n);
    read_line(in, sizeof(in));
    int idx = in[0] - '1';
    if (idx < 0 || idx >= n || in[1]) { kprintf("  zruseno\n"); return; }
    installer::Target& tg = t[idx];

    bool clean = true;
    if (tg.has_enoaos) {
        bool older = sys_info::compare_versions(sys_info::version(), tg.version) < 0;
        kprintf("  Na disku je EnoaOS %s.\n  [a] %s na %s (zachova ucty, licenci a data)\n  [c] cista instalace (smaze vse)\n",
                tg.version, older ? "PRECHOD NA STARSI VERZI" : "aktualizovat", sys_info::version());
        if (older) { kset_color(color::ORANGE); kprintf("  Pozor: toto ISO je starsi nez nainstalovany system.\n"); kreset_color(); }
        kprintf("  volba [a/c/n]: ");
        read_line(in, sizeof(in));
        if (in[0] == 'a' || in[0] == 'A' || !in[0]) clean = false;
        else if (in[0] != 'c' && in[0] != 'C') { kprintf("  zruseno\n"); return; }
    }
    if (clean && tg.disk->logical_block > 512) {
        kset_color(color::RED);
        kprintf("  %s ma sektory %u B; instalace zatim umi jen disky s 512 B sektory (vetsina SSD je tak z vyroby)\n",
                tg.disk->name, tg.disk->logical_block);
        kreset_color();
        return;
    }
    if (clean) {
        kset_color(color::RED);
        kprintf("  VAROVANI: vsechna data na %s (%lu MiB) budou smazana.\n", tg.disk->name, tg.disk->sectors >> 11);
        kreset_color();
        kprintf("  Pro pokracovani napis ANO: ");
        read_line(in, sizeof(in));
        if (strcmp(in, "ANO")) { kprintf("  zruseno\n"); return; }
    }
    uint64_t t0 = timer::uptime_ms();
    int e = clean ? installer::install_clean(tg.disk) : installer::upgrade(tg.disk);
    if (e) { report(e, clean ? "instalace" : "aktualizace", tg.disk->name); return; }
    kset_color(color::GREEN);
    kprintf("\n  Hotovo za %lu s. Vyjmi ISO z virtualni mechaniky a restartuj prikazem reboot.\n", (timer::uptime_ms() - t0) / 1000);
    if (clean) kprintf("  Pri prvnim startu z disku se vytvori ucet a zada licencni klic.\n");
    kreset_color();
}

// ---------------------------------------------------------------- updater
void cmd_update(const char* arg) {
    if (sys_info::live()) { err("  v live rezimu se aktualizuje pres install\n"); return; }
    char sub[16]; int i = 0;
    while (arg[i] && arg[i] != ' ' && i < 15) { sub[i] = arg[i]; i++; }
    sub[i] = 0;
    const char* rest = arg + i; while (*rest == ' ') rest++;

    if (!sub[0] || !strcmp(sub, "status")) {
        char v[16] = "?";
        sys_info::installed_version("/", v, sizeof(v));
        kprintf("  nainstalovana verze : %s\n  bezici jadro        : %s\n", v, sys_info::version());
        char prev[16];
        if (!slots::print_status()) {               // original layout without slots: file backups
            if (updater::last_backup(prev, sizeof(prev)) == vfs::OK) kprintf("  zaloha pro navrat   : %s   (update rollback)\n", prev);
            else kprintf("  zaloha pro navrat   : zadna\n");
        }
        const uint8_t* uk = updater::signing_key();
        kprintf("  klic aktualizaci    : %02x%02x%02x%02x%02x%02x%02x%02x...%s\n", uk[0], uk[1], uk[2], uk[3], uk[4], uk[5], uk[6], uk[7],
                updater::dev_key() ? "  (VYVOJOVY - jen pro testy)" : "");
        kprintf("  kanal               : %s%s  (update channel stable|beta|dev)\n  automaticky         : %s  (update policy off|notify|auto)\n",
                update_channel::track(), update_channel::custom() ? ", vlastni adresa" : "", update_channel::policy_name(update_channel::policy()));
        char staged[16];
        if (update_channel::staged_version(staged, sizeof(staged)))
            { kset_color(color::GREEN); kprintf("  pripraveno          : EnoaOS %s se nainstaluje pri pristim startu (reboot)\n", staged); kreset_color(); }
        else if (const char* v = update_channel::available())
            { kset_color(color::YELLOW); kprintf("  k dispozici         : EnoaOS %s   (update online)\n", v); kreset_color(); }
        else if (const char* v = update_channel::waiting())
            kprintf("  vydano              : EnoaOS %s, ceka na schvalenou cestu aktualizace\n", v);
        kprintf("  prikazy             : update check | update online | update apply SOUBOR.enu\n");
        return;
    }
    if (!strcmp(sub, "check") && !*rest) {                    // online check
        update_channel::Release r;
        char msg[200];
        kprintf("  kanal %s\n", update_channel::url());
        bool ok = update_channel::check(r, msg, sizeof(msg));
        kset_color(!ok ? color::RED : update_channel::is_newer(r) || update_channel::waiting() ? color::YELLOW : color::GREEN);
        kprintf("  %s\n", msg); kreset_color();
        if (ok && update_channel::is_newer(r)) kprintf("  stahnout a pripravit: update online\n");
        char warn[200];
        if (update_channel::recovery(warn, sizeof(warn))) { kset_color(color::YELLOW); kprintf("  %s\n", warn); kreset_color(); }
        return;
    }
    if (!strcmp(sub, "report") && !*rest) {
        char body[256];
        kprintf("  hlaseni vysledku aktualizaci: %s  (update report on|off)\n", update_report::enabled() ? "zapnuto" : "vypnuto");
        kprintf("  posila se jen: verze, predchozi verze, kanal a vysledek (nainstalovano / vraceno). Zadne ID ani jmena.\n");
        if (update_report::pending(body, sizeof(body))) kprintf("  ceka na odeslani: %s\n", body);
        return;
    }
    if (!strcmp(sub, "channel") && !*rest) {
        kprintf("  kanal %s%s\n  %s\n", update_channel::track(), update_channel::custom() ? "  (vlastni adresa z /etc/update-channel)" : "", update_channel::url());
        return;
    }
    if (!users::current()->admin) { err("  aktualizovat muze jen administrator\n"); return; }
    if (!strcmp(sub, "report")) {
        bool on = !strcmp(rest, "on");
        if (!on && strcmp(rest, "off")) { kprintf("  pouziti: update report on|off\n"); return; }
        int e = update_report::set_enabled(on);
        if (e) report(e, "update report", rest);
        else kprintf("  hlaseni vysledku aktualizaci %s\n", on ? "zapnuto" : "vypnuto (cekajici hlaseni smazano)");
        return;
    }
    if (!strcmp(sub, "channel")) {
        int e = update_channel::set_track(rest);
        if (e == vfs::E_INVAL) { kprintf("  pouziti: update channel stable|beta|dev\n"); return; }
        if (e) { report(e, "update channel", rest); return; }
        if (update_channel::custom()) kprintf("  pozor: /etc/update-channel urcuje vlastni adresu a ma prednost\n");
        kset_color(color::GREEN); kprintf("  kanal aktualizaci: %s%s\n", rest,
            !strcmp(rest, "stable") ? "" : !strcmp(rest, "beta") ? "  (zkusebni verze)" : "  (vyvojove sestaveni - jen pro testy)");
        kreset_color();
        return;
    }
    if (!strcmp(sub, "apply") || !strcmp(sub, "check")) {
        bool force = false;
        if (!strncmp(rest, "--force ", 8)) { force = true; rest += 8; while (*rest == ' ') rest++; }
        if (!*rest) { kprintf("  pouziti: update %s [--force] SOUBOR.enu\n", sub); return; }
        char path[vfs::PATH_MAX];
        if (!resolve(rest, path)) return;
        updater::Manifest m;
        const char* why = nullptr;
        int e = updater::verify(path, &m, &why);
        if (e) { err("  balik odmitnut: %s\n", why ? why : vfs::strerror(e)); return; }
        kprintf("  balik EnoaOS %s, %u souboru, %lu KiB, podpis EnoaSoft OK%s\n", m.version, m.files, m.payload >> 10,
                license::dev_key() ? " (DEV KEY)" : "");
        if (!strcmp(sub, "check")) return;
        e = updater::apply(path, force, &why);
        if (e) { err("  aktualizace selhala: %s\n", why ? why : vfs::strerror(e)); return; }
        kset_color(color::GREEN); kprintf("  Aktualizovano na %s. Restartuj (reboot). Navrat: update rollback\n", m.version); kreset_color();
        return;
    }
    if (!strcmp(sub, "online")) {
        update_channel::Release r;
        char msg[220];
        kprintf("  kanal %s\n", update_channel::url());
        if (!update_channel::check(r, msg, sizeof(msg))) { err("  %s\n", msg); return; }
        if (!update_channel::is_newer(r)) { kset_color(color::GREEN); kprintf("  %s\n", msg); kreset_color(); return; }
        if (r.notes[0]) kprintf("  %s\n", r.notes);
        kprintf("  stahuji EnoaOS %s (%lu KiB)...\n", r.version, r.size >> 10);
        bool ok = update_channel::stage(r, msg, sizeof(msg), [](uint64_t done, uint64_t total) {
            static uint64_t last;
            if (total && (done == total || done - last >= total / 4)) { kprintf("  %lu %%\n", done * 100 / total); last = done; }
        });
        kset_color(ok ? color::GREEN : color::RED); kprintf("  %s\n", msg); kreset_color();
        if (ok) kprintf("  Restartuj prikazem reboot. Navrat po instalaci: update rollback\n");
        return;
    }
    if (!strcmp(sub, "policy")) {
        update_channel::Policy p;
        if (!strcmp(rest, "off")) p = update_channel::OFF;
        else if (!strcmp(rest, "notify")) p = update_channel::NOTIFY;
        else if (!strcmp(rest, "auto")) p = update_channel::AUTO;
        else { kprintf("  pouziti: update policy off|notify|auto   (ted: %s)\n", update_channel::policy_name(update_channel::policy())); return; }
        int e = update_channel::set_policy(p);
        if (e) report(e, "update policy", rest);
        else kprintf("  %s\n", p == update_channel::AUTO ? "aktualizace se stahnou automaticky a nainstaluji pri startu"
                                  : p == update_channel::NOTIFY ? "system jen oznami novou verzi" : "automaticka kontrola vypnuta");
        return;
    }
    if (!strcmp(sub, "rollback")) {
        char ver[16];
        const char* why = nullptr;
        int e = updater::rollback(ver, sizeof(ver), &why);
        if (e) { err("  navrat selhal: %s\n", why ? why : vfs::strerror(e)); return; }
        kset_color(color::GREEN); kprintf("  Obnovena verze %s. Restartuj (reboot).\n", ver); kreset_color();
        return;
    }
    kprintf("  pouziti: update [status | check [SOUBOR] | online | apply [--force] SOUBOR | rollback | policy off|notify|auto | channel stable|beta|dev | report on|off]\n");
}

// Write/verify/restore only on disposable whole disks without detected
// partitions or nonzero sampled metadata/test ranges. Not proof of an empty disk.
void cmd_disktest(const char* arg) {
    if (!users::current()||!users::current()->admin) { err("  jen pro administratora\n"); return; }
    BlockDevice* d = *arg ? block::find(arg) : nullptr;
    if (!d) { kprintf("  pouziti: disktest DISK   (disky: disks)\n"); return; }
    if(d->parent||!d->write||(strncmp(d->name,"nvme",4)&&strncmp(d->name,"sata",4)&&strncmp(d->name,"usb",3))){
        err("  disktest: odmitnuto (jen testovaci cele disky)\n");return;
    }
    for(int i=0;i<block::count();i++){
        auto* p=block::get(i);
        if(p&&p->parent==d){err("  disktest: odmitnuto (disk obsahuje oddily)\n");return;}
    }
    if (d->sectors < 4096) { err("  disk je prilis maly\n"); return; }
    const uint32_t ranges[][2] = {{1, 1}, {3, 5}, {7, 9}, {8, 16}, {13, 300}};
    auto* orig = (uint8_t*)kmalloc(300 * 512);
    auto* buf = (uint8_t*)kmalloc(300 * 512);
    if(!orig||!buf){kfree(orig);kfree(buf);err("  disktest: nedostatek pameti\n");return;}
    uint64_t base = d->sectors - 2048;
    auto zero_range=[&](uint64_t lba,uint32_t count){
        if(!block::read(d,lba,count,orig))return false;
        for(uint32_t i=0;i<count*512;i++)if(orig[i])return false;
        return true;
    };
    bool empty=zero_range(0,8)&&zero_range(d->sectors-8,8);
    for(auto& r:ranges)if(empty)empty=zero_range(base+r[0],r[1]);
    if(!empty){
        kfree(orig);kfree(buf);
        err("  disktest: odmitnuto (neprazdna nebo necitelna testovaci oblast)\n");return;
    }
    bool ok = true;
    for (auto& r : ranges) {
        uint64_t lba = base + r[0]; uint32_t n = r[1];
        if (!block::read(d, lba, n, orig)) { kprintf("  cteni LBA %lu+%u selhalo\n", lba, n); ok = false; break; }
        for (uint32_t i = 0; i < n * 512; i++) buf[i] = (uint8_t)(i * 31 + lba + n);
        bool w = block::write(d, lba, n, buf);
        memset(buf, 0, n * 512);
        bool rd = w && block::read(d, lba, n, buf);
        bool same = rd;
        for (uint32_t i = 0; same && i < n * 512; i++) same = buf[i] == (uint8_t)(i * 31 + lba + n);
        bool restored = block::write(d,lba,n,orig)&&block::read(d,lba,n,buf)&&!memcmp(orig,buf,n*512);
        kprintf("  LBA %lu +%-3u zapis %s, cteni %s, shoda %s, obnova %s\n", lba, n, w ? "ok" : "CHYBA", rd ? "ok" : "CHYBA",
                same ? "ok" : "CHYBA", restored ? "ok" : "CHYBA");
        ok = ok && w && rd && same && restored;
        if(!ok)break;
    }
    kfree(orig); kfree(buf);
    kset_color(ok ? color::GREEN : color::RED);
    kprintf("  %s: %s (sektor %u B)\n", d->name, ok ? "test disku prosel" : "test disku SELHAL", d->logical_block ? d->logical_block : 512);
    kreset_color();
}

void cmd_usb(const char*) {
    if (!xhci::controllers()) { kprintf("  zadny USB 3 (xHCI) radic nenalezen\n"); return; }
    static xhci::DeviceInfo list[32];
    int n = xhci::devices(list, 32);
    kprintf("  %d radic(u) xHCI, %d zarizeni\n", xhci::controllers(), n);
    for (int i = 0; i < n; i++) {
        char at[24];
        xhci::path(list[i], at, sizeof(at));
        char indent[12] = ""; for (int k = 0; k < list[i].depth && k < 5; k++) { indent[2 * k] = ' '; indent[2 * k + 1] = ' '; indent[2 * k + 2] = 0; }
        kprintf("  radic %u port %-8s %s%04x:%04x  %-11s %-13s %s\n", list[i].controller, at, indent,
                list[i].vendor, list[i].product, xhci::speed_name(list[i].speed), list[i].role, list[i].detail);
    }
}

struct Cmd { const char* name; void (*fn)(const char*); const char* desc; };
void cmd_keymap(const char* arg) {
    if (!*arg) {
        kprintf("  klavesnice: %s (keymap cz|us, Ctrl+Alt+C / Ctrl+Alt+U)\n",
                keyboard::layout() == keyboard::Layout::CZ ? "CZ QWERTZ" : "US QWERTY");
        return;
    }
    if (strcmp(arg, "cz") && strcmp(arg, "us")) { kprintf("  pouziti: keymap [cz|us]\n"); return; }
    keyboard::set_layout(!strcmp(arg, "cz") ? keyboard::Layout::CZ : keyboard::Layout::US);
    fs_policy::Grant grant(fs_policy::SETTINGS);
    int e = vfs::write_all("/etc/keymap", arg, 2);
    if (e) err("  rozlozeni zmeneno, ulozeni selhalo: %s\n", vfs::strerror(e));
    cmd_keymap("");
}
void assistant_repaint(){
    IrqGuard g;console::show_assistant(assistant_input,assistant_reply);
}
void cmd_assistant(const char* request){
    bool panel=console::desktop_enabled()&&console::overlay()==console::Overlay::Assistant;
    if(!*request){
        assistant_confirm=false;assistant_decoder.reset();assistant_input[0]=0;
        ksnprintf(assistant_reply,sizeof assistant_reply,"Vítej. Jsem EnoaK, offline asistent EnoaOS. Zkus: verze, paměť, stav sítě, projekt, otevři Studio, koš nebo pomoc.");
        if(console::desktop_enabled()){assistant_repaint();return;}
        kprintf("EnoaK: %s\n",assistant_reply);return;
    }
    using assistant::Intent;
    auto intent=assistant::classify(request);
    bool confirm=assistant_confirm;assistant_confirm=false;
    int action=0;
    switch(intent){
    case Intent::Help:
        ksnprintf(assistant_reply,sizeof assistant_reply,"Umím: verze, paměť, síť, projekt, otevři soubory, nastavení, Studio, koš, Temp, programy a česká klávesnice.");
        break;
    case Intent::Version:ksnprintf(assistant_reply,sizeof assistant_reply,"Používáš EnoaOS %s.",sys_info::version());break;
    case Intent::Memory:ksnprintf(assistant_reply,sizeof assistant_reply,"Paměť: %lu / %lu MiB, volných %lu MiB.",pmm::used_bytes()>>20,pmm::total_bytes()>>20,pmm::free_bytes()>>20);break;
    case Intent::Network:network::describe(assistant_reply,sizeof assistant_reply);break;
    case Intent::Project:{
        if(!studio_project[0]){ksnprintf(assistant_reply,sizeof assistant_reply,"V této relaci ještě nebyl otevřen projekt přes Studio.");break;}
        char path[vfs::PATH_MAX],report[160]{};
        ksnprintf(path,sizeof path,"%s/.enoa-studio-status",studio_project);
        auto* f=vfs::open(path);
        if(f){auto n=vfs::read(f,report,sizeof(report)-1);vfs::close(f);if(n<0)report[0]=0;else report[n]=0;}
        const char* status="Výsledek buildu zatím není k dispozici.";
        if(!strncmp(report,"ENOASTUDIO1\n",12)){
            status=report+12;for(char* p=report+12;*p;p++)if((uint8_t)*p<32||(uint8_t)*p>126)*p=' ';
        }
        ksnprintf(assistant_reply,sizeof assistant_reply,"Projekt: %s\n%s",studio_project,status);break;
    }
    case Intent::Files:ksnprintf(assistant_reply,sizeof assistant_reply,"Otevírám Soubory.");action=1;break;
    case Intent::Settings:ksnprintf(assistant_reply,sizeof assistant_reply,"Otevírám Nastavení.");action=2;break;
    case Intent::Studio:ksnprintf(assistant_reply,sizeof assistant_reply,"Otevírám Enoa Studio.");action=3;break;
    case Intent::Trash:ksnprintf(assistant_reply,sizeof assistant_reply,"Otevírám koš.");action=console::DesktopTrash;break;
    case Intent::Temp:ksnprintf(assistant_reply,sizeof assistant_reply,"Otevírám dočasné soubory.");action=console::DesktopTemp;break;
    case Intent::Apps:ksnprintf(assistant_reply,sizeof assistant_reply,"Otevírám instalované programy.");action=console::DesktopPrograms;break;
    case Intent::CzechKeyboard:
        if(panel){assistant_confirm=true;ksnprintf(assistant_reply,sizeof assistant_reply,"Přepnout klávesnici na CZ? Napiš ano nebo ne.");}
        else {ksnprintf(assistant_reply,sizeof assistant_reply,"Změnu potvrď v okně EnoaK: spusť enoak a napiš česká klávesnice.");}
        break;
    case Intent::Yes:
        if(panel&&confirm){
            keyboard::set_layout(keyboard::Layout::CZ);
            fs_policy::Grant grant(fs_policy::SETTINGS);
            int e=vfs::write_all("/etc/keymap","cz",2);
            ksnprintf(assistant_reply,sizeof assistant_reply,e?"Klávesnice CZ nastavena, uložení selhalo.":"Klávesnice přepnuta na CZ.");
        }else ksnprintf(assistant_reply,sizeof assistant_reply,"Žádná akce nečeká na potvrzení.");
        break;
    case Intent::No:ksnprintf(assistant_reply,sizeof assistant_reply,"Zrušeno.");break;
    default:ksnprintf(assistant_reply,sizeof assistant_reply,"Tomuto dotazu zatím nerozumím. Napiš pomoc. Pracuji offline, bez jazykového modelu.");break;
    }
    assistant_input[0]=0;assistant_decoder.reset();
    // In a GUI session keep the response inside Assistant. On direct CLI calls
    // print it, so scripts and text-only sessions can inspect the result.
    if(panel)assistant_repaint();
    else kprintf("EnoaK: %s\n",assistant_reply);
    if(action&&console::desktop_enabled()){
        if(action==1)cmd_files("");
        else if(action==2)settings_window();
        else if(action==3)cmd_studio("");
        else desktop_action(action);
    }
}
void assistant_key(int c){
    unsigned n=strlen(assistant_input);
    if(c==27){assistant_confirm=false;IrqGuard g;console::minimize_focused();return;}
    if(c=='\n'){if(n){char request[160];memcpy(request,assistant_input,n+1);cmd_assistant(request);}return;}
    if(c==8){assistant_input[utf8::previous_start(assistant_input,n)]=0;assistant_decoder.reset();assistant_repaint();return;}
    if(c<32||c>255)return;
    uint32_t cp;if(!assistant_decoder.feed(uint8_t(c),cp)||cp<32||cp==127)return;
    char bytes[4];unsigned m=utf8::encode(cp,bytes);
    if(n+m>=sizeof assistant_input)return;
    memcpy(assistant_input+n,bytes,m);assistant_input[n+m]=0;assistant_repaint();
}

// The introductory screen does not read or discard keyboard input.
void intro_animation(bool welcome){
    if(!console::desktop_enabled())return;
    if(welcome&&audio::available()){
        const auto* u=users::current();char path[vfs::PATH_MAX];vfs::Inode node;
        if(u&&strcmp(u->home,"/")&&vfs::normalize(u->home,"AppData/intro.wav",path,sizeof(path))&&vfs::lookup(path,node)&&!node.dir)
            audio::play_async(path);
        else audio::play_async("/system/audio/welcome.wav");
    }
    for(unsigned frame=0;frame<console::STARTUP_FRAMES;frame++){
        {IrqGuard g;console::show_startup(welcome,frame);}
        sched::sleep_ms(welcome?80:40);
    }
    {IrqGuard g;console::show_terminal(true);}
}
bool intro_preference(char* path){
    const auto* user=users::current();
    return user&&strcmp(user->home,"/")&&vfs::normalize(user->home,"AppData/intro.conf",path,vfs::PATH_MAX);
}
bool welcome_enabled(){
    char path[vfs::PATH_MAX],value[4]{};
    if(!intro_preference(path))return false;
    auto* f=vfs::open(path);
    if(!f)return true;
    auto n=vfs::read(f,value,3);vfs::close(f);
    return n!=3||strcmp(value,"off");
}
void cmd_audio(const char* arg){
    if(!strcmp(arg,"hda")){audio::probe_hda();return;}
    if(!strcmp(arg,"hdatest")){audio::probe_hda(true);return;}
    if(!strcmp(arg,"stop")){audio::stop();return;}
    if(!strcmp(arg,"test")){if(!audio::play_async("/system/audio/welcome.wav"))kprintf("  audio: nedostupne nebo zaneprazdnene\n");return;}
    kprintf("  Audio AC97: %s (%s)\n",audio::status(),audio::available()?"dostupne":"nedostupne");
    kprintf("  HD Audio: %u radic(u), ovladac prehravani zatim neni\n",audio::hda_count());
    for(int i=0;i<pci::count();i++){
        const auto& d=pci::get(i);
        if(d.class_code==4&&d.subclass==3)kprintf("    HDA %02x:%02x.%x %04x:%04x\n",d.bus,d.slot,d.func,d.vendor,d.device);
    }
}
void cmd_intro(const char* arg){
    if(!strcmp(arg,"preview")){intro_animation(true);return;}
    if(!*arg){kprintf("  intro: %s (intro on|off|preview)\n",welcome_enabled()?"on":"off");return;}
    char path[vfs::PATH_MAX];
    if((strcmp(arg,"on")&&strcmp(arg,"off"))||!intro_preference(path)){
        kprintf("  pouziti: intro on|off|preview\n");return;
    }
    if(!strcmp(arg,"off"))audio::stop();
    int e=vfs::write_all(path,arg,strlen(arg));
    if(e)kprintf("  intro: %s\n",vfs::strerror(e));
    else kprintf("  intro: %s\n",arg);
}
const Cmd CMDS[] = {
    {"audio",    cmd_audio,    "stav zvuku, audio test|stop|hda"},
    {"intro",    cmd_intro,    "uvitaci animace (on|off|preview)"},
    {"enoak",   cmd_assistant,   "offline asistent EnoaOS (enoak pomoc)"},
    {"help",     cmd_help,     "tento seznam"},
    {"web",cmd_web,"Enoa Web [http://server/cesta]"},
    {"net",cmd_net,"sitovy adapter, IPv4, brana a DNS"},
    {"http",cmd_http,"nacti HTTP stranku do terminalu"},
    {"files",cmd_files,"Enoa Soubory (F3)"},
    {"keymap",   cmd_keymap,   "rozlozeni klavesnice cz|us"},
    {"start",    [](const char*) { IrqGuard g; console::set_desktop(true); console::toggle_start(); }, "nabidka Start (Win / F1)"},
    {"settings", [](const char*) { { IrqGuard g; console::set_desktop(true); } settings_window(); }, "nastaveni systemu (F2)"},
    {"desktop",  [](const char*) { IrqGuard g; console::set_desktop(true); console::show_terminal(false); }, "plocha (Enter / Ctrl+T otevre terminal)"},
    {"terminal", [](const char*) { IrqGuard g; console::set_desktop(true); }, "Enoa Terminal v okne"},
    {"console",  [](const char*) { IrqGuard g; console::set_desktop(false); }, "konzole pres celou obrazovku"},
    {"about",    cmd_about,    "informace o systemu"},
    {"ls",       cmd_ls,       "obsah adresare"},
    {"cd",       cmd_cd,       "zmen adresar"},
    {"pwd",      [](const char*) { kprintf("%s\n", cwd); }, "aktualni adresar"},
    {"cat",      cmd_cat,      "vypis textovy soubor"},
    {"mkdir",    cmd_mkdir,    "vytvor adresar"},
    {"rm",       cmd_rm,       "smaz soubor nebo prazdny adresar"},
    {"trash",    cmd_trash,    "presun vlastni soubor do kose"},
    {"restore",  cmd_restore,  "obnov soubor z kose podle jmena"},
    {"purge",    cmd_purge,    "trvale smaz polozku kose podle jmena"},
    {"touch",    cmd_touch,    "vytvor prazdny soubor"},
    {"cp",       cmd_cp,       "zkopiruj soubor"},
    {"date",     cmd_date,     "datum a cas (RTC)"},
    {"whoami",   cmd_whoami,   "prihlaseny uzivatel"},
    {"users",    cmd_users,    "seznam uctu"},
    {"useradd",  cmd_useradd,  "novy ucet (admin)"},
    {"passwd",   cmd_passwd,   "zmen heslo"},
    {"logout",   [](const char*) { logout_requested = true; }, "odhlasit"},
    {"licence",  cmd_license,  "cesky alias prikazu license"},
    {"license",  cmd_license,  "licence EnoaOS (activate, remove, editions)"},
    {"wallpaper",cmd_wallpaper,"tapeta plochy (od edice Osobni)"},
    {"bundles",  cmd_bundles,  "baliky aplikaci (bundles install JMENO)"},
    {"apps",     cmd_apps,     "seznam nainstalovanych aplikaci"},
    {"security", cmd_security, "Enoa Security: centrum ochrany (open|status)"},
    {"secscan",  cmd_secscan,  "Enoa Security: testovaci kontrola souboru"},
    {"secdefs",  cmd_secdefs,  "Enoa Security: lokalni diagnostika podpisu (verify|scan)"},
    {"secdb", cmd_secdb, "Enoa Security: experimentální databáze (status|restore|load|stage|scan)"},
    {"peimports",cmd_peimports,"EWCL staticke importy funkci PE (bez spusteni)"},
    {"pecheck",  cmd_pecheck,  "EWCL izolovane mapovani (move SOUBOR; bez spusteni)"},
    {"exeinfo",  cmd_exeinfo,  "inspekce ELF a Windows PE bez spusteni"},
    {"appinstall",cmd_appinstall,"instaluj vlastni ELF64/ELF32 (JMENO SOUBOR; admin)"},
    {"studio",cmd_studio,"Enoa Studio IDE (new c|lua|web|empty JMENO; open JMENO; web)"},
    {"install",  cmd_install,  "instalace z ISO na disk (live rezim)"},
    {"update",   cmd_update,   "aktualizace systemu (status, apply, rollback)"},
    {"aktualizace", [](const char*) { { IrqGuard g; console::set_desktop(true); } updates_window(); }, "okno Aktualizace na plose"},
    {"disks",    cmd_disks,    "disky, oddily, souborovy system"},
    {"mountro",  cmd_mountro,  "pripoji 4Kn NVMe oddil pouze pro cteni (admin)"},
    {"hwreport", cmd_hwreport, "read-only hardware report pro fyzicke PC"},
    {"lspci",    cmd_lspci,    "zarizeni na PCI"},
    {"run",      [](const char* a) { run_program(a, false); }, "spust program z /bin (Ctrl+C ukonci)"},
    {"usb",      cmd_usb, "USB radice a pripojena zarizeni"},
    {"disktest", cmd_disktest, "zapisovy test jen na prazdne testovaci oblasti celeho disku"},
    {"bg",       [](const char* a) { run_program(a, true); },  "spust program na pozadi"},
    {"runwin",   [](const char* a) {
        const auto* u=users::current();
        if(!u||!u->admin){err("  runwin: jen administrator\n");return;}
        run_program(a,false,false,true);
    }, "experimentalni PE32 konzole (admin, omezeny KERNEL32)"},
    {"run32",    [](const char* a) {
        const auto* u=users::current();
        if(!u||!u->admin){err("  run32: jen administrator\n");return;}
        run_program(a,false,true);
    }, "experimentalni nativni ELF32 (admin, omezeny ABI)"},
    {"taskmgr",  [](const char*) {kprintf("  Task Manager: opening\n");IrqGuard g;console::show_tasks();}, "Spravce uloh"},
    {"ps",       cmd_ps,       "bezici thready a procesy"},
    {"kill",     cmd_kill,     "ukonci proces podle PID"},
    {"mem",      cmd_mem,      "vyuziti pameti a heapu"},
    {"perf",     cmd_perf,     "mereni CPU/RAM za 1..30 sekund"},
    {"memmap",   cmd_memmap,   "mapa pameti od bootloaderu"},
    {"cpu",      cmd_cpu,      "informace o procesoru"},
    {"acpi",     cmd_acpi,     "ACPI tabulky, APIC, IRQ"},
    {"power",    cmd_power,    "ACPI napajeci registry a test casovace (pouze cteni)"},
    {"uptime",   cmd_uptime,   "doba behu"},
    {"alloc",    cmd_alloc,    "test PMM: alokuj a uvolni N stranek"},
    {"heaptest", cmd_heaptest, "zatezovy test kmalloc/kfree"},
    {"peek",     cmd_peek,     "precti 8 B z virtualni adresy"},
    {"echo",     cmd_echo,     "vypis text (echo TEXT > SOUBOR, >> pripoji)"},
    {"clear",    [](const char*) { console::clear(); }, "vycisti obrazovku (Ctrl+L)"},
    {"int3",     [](const char*) { asm volatile("int3"); kprintf("  ...a jsme zpet v shellu.\n"); }, "test breakpointu"},
    {"crash",    [](const char*) { *(volatile uint64_t*)0x10 = 1; }, "NULL zapis v kernelu (panic)"},
    {"reboot",   [](const char*) { acpi::reboot(); }, "restart"},
    {"shutdown", [](const char*) { kprintf("  vypinam...\n"); acpi::shutdown(); }, "vypnuti pres ACPI"},
};

void cmd_help(const char*) {
    for (auto& c : CMDS) {
        kset_color(color::CYAN); kprintf("  %-10s", c.name);
        kset_color(color::GREY); kprintf("%s\n", c.desc);
    }
    kreset_color();
}



void first_boot_setup() {
    kset_color(color::ORANGE);
    kprintf("\n  ==== Vitej v EnoaOS - prvni spusteni ====\n\n");
    kreset_color();
    if (!vfs::root_fs() || !vfs::root_fs()->writable()) { err("  disk neni zapisovatelny - ucet nelze ulozit\n"); return; }
    if(console::desktop_enabled() && guides::local_account())return;
    char name[users::NAME_MAX + 1], pw[64], host[32];
    for (;;) {
        kprintf("  jmeno uzivatele (mala pismena): ");
        read_line(name, sizeof(name));
        if (users::valid_name(name)) break;
        err("  neplatne jmeno - zacni pismenem, pouzij a-z 0-9 _ - .\n");
    }
    while (!new_password(pw, sizeof(pw))) err("  zkus to znovu\n");
    kprintf("  nazev pocitace [enoaos]: ");
    read_line(host, sizeof(host));
    if (!host[0]) memcpy(host, "enoaos", 7);
    int e = users::add(name, pw, true);
    if (e) { report(e, "ucet", name); return; }
    users::set_hostname(host);
    kset_color(color::GREEN); kprintf("\n  Ucet %s (administrator) vytvoren, domov /Users/%s.\n", name, name); kreset_color();

    // license
    kprintf("\n  Licencni klic EnoaOS (Enter = edice Free, /cesta = soubor .lic):\n  > ");
    char key[LINE_MAX];
    read_line(key, sizeof(key));
    if (key[0]) {
        char* text = nullptr;
        if (key[0] == '/') {
            uint8_t* d; uint64_t n;
            if (vfs::read_all(key, &d, &n)) { text = (char*)kmalloc(n + 1); memcpy(text, d, n); text[n] = 0; kfree(d); }
        }
        license::Info li;
        if (license::activate(text ? text : key, &li) == vfs::OK) {
            kset_color(color::GREEN); kprintf("  Licence: EnoaOS %s pro %s\n", license::edition_name(li.edition), li.licensee); kreset_color();
            online_activation_step();
        } else {
            err("  klic neplati (%s) - pokracuji jako Free, aktivovat lze pozdeji prikazem license\n",
                li.problem ? li.problem : "chyba");
        }
        kfree(text);
    }
    appearance::refresh_watermark();

    // optional components (EnoaSoft edition)
    if (license::enoasoft_bundle()) {
        kprintf("\n  Nainstalovat balik EnoaSoft (Enoa hub, nastroje EnoaSoft)? [A/n] ");
        char yn[8]; read_line(yn, sizeof(yn));
        if (yn[0] != 'n' && yn[0] != 'N') {
            int e = bundles::install("enoasoft");
            if (e) report(e, "balik", "enoasoft"); else { kset_color(color::GREEN); kprintf("  balik EnoaSoft nainstalovan do /Program Files/enoasoft\n"); kreset_color(); }
        }
    }
    kprintf("\n");
}

void login_field(char* output, int capacity, const char* username, bool secret, const char* message) {
    if (!console::desktop_enabled()) {
        kprintf("%s: ", secret ? "heslo" : "login");
        read_line(output, capacity, secret);
        return;
    }
    int length = 0; unsigned chars = 0;
    output[0] = 0;
    utf8::Decoder decoder;
    for (;;) {
        { IrqGuard g; console::show_login(secret ? username : output, chars, secret, message); }
        uint8_t c = (uint8_t)keyboard::getchar();
        if (c == '\n') { output[length] = 0; return; }
        if (c == '\b') {
            decoder.reset();
            if (length) { length = (int)utf8::previous_start(output, length); chars--; output[length] = 0; }
            continue;
        }
        uint32_t rune;
        if (!decoder.feed(c, rune) || rune < 32 || rune == 127) continue;
        if (!secret && rune >= 127) continue; // account names are ASCII
        char bytes[4]; unsigned count = utf8::encode(rune, bytes);
        if (length + (int)count >= capacity) continue;
        memcpy(output + length, bytes, count); length += count; output[length] = 0; chars++;
    }
}

// Packages land here from the online channel (update online / policy auto,
// sys/update_channel.cpp) or are copied by hand; both are re-verified here.
void prelogin_update() {
    fs_policy::Grant grant(fs_policy::BOOT | fs_policy::SYSTEM | fs_policy::UPDATE);
    const char* path = "/system/update/pending.enu";
    vfs::Inode pending;
    if (!vfs::lookup(path, pending)) return;
    auto splash = [](const char* message) { IrqGuard g; console::show_update(message); };
    splash("Overuji podpis aktualizace...");
    updater::Manifest manifest; const char* why = nullptr;
    int e = updater::verify(path, &manifest, &why);
    if (e) { splash("Aktualizace odmitnuta. Pokracuji k prihlaseni."); sched::sleep_ms(2000); return; }
    char installed[16];
    e = sys_info::installed_version("", installed, sizeof(installed));
    if (e || sys_info::compare_versions(manifest.version, installed) <= 0) return;
    splash("Instaluji overenou aktualizaci...");
    e = updater::apply(path, false, &why);
    if (e) { splash("Aktualizace selhala. Pokracuji k prihlaseni."); sched::sleep_ms(2000); return; }
    vfs::unlink(path);
    splash("Aktualizace dokoncena. Restartuji...");
    sched::sleep_ms(1000);
    acpi::reboot();
}

bool login_prompt() {
    char name[users::NAME_MAX + 1], pw[64];
    login_field(name, sizeof(name), "", false, "Zadejte jmeno sveho uctu");
    if (!name[0]) return false;
    login_field(pw, sizeof(pw), name, true, "Prihlaste se heslem");
    users::User u;
    bool valid = users::verify(name, pw, &u);
    volatile char* clear = pw; for (unsigned i = 0; i < sizeof(pw); i++) clear[i] = 0;
    if (!valid) {
        { IrqGuard g; console::show_login(name, 0, true, "Nespravne jmeno nebo heslo"); }
        sched::sleep_ms(1500); return false;
    }
    { IrqGuard g; console::show_terminal(true); console::clear(); }
    users::login(u);
    int profile_error = users::ensure_profile(u);
    if (profile_error) kprintf("\n  Uživatelské složky: %s\n",vfs::strerror(profile_error));
    memcpy(cwd, u.home, strlen(u.home) + 1);
    kset_color(color::GREEN); kprintf("\nAhoj %s!", u.name); kreset_color();
    if (license::current().edition == license::FREE) {
        kset_color(color::ORANGE);
        kprintf("\nPouzivas EnoaOS Free. Licence Osobni odemkne tapety a odstrani vodoznak - prikaz license.");
        kreset_color();
    }
    char staged[16];
    if (update_channel::staged_version(staged, sizeof(staged))) {
        kset_color(color::CYAN); kprintf("\nEnoaOS %s je pripraven, nainstaluje se pri pristim startu.", staged); kreset_color();
    } else if (const char* v = update_channel::available()) {
        kset_color(color::CYAN); kprintf("\nK dispozici je EnoaOS %s - update online", v); kreset_color();
    }
    if(welcome_enabled())intro_animation(true);
    return true;
}

} // namespace

namespace shell {

void session();

void run(const enoa::BootInfo* bi) {
    boot = bi;
    uint8_t* saved_layout; uint64_t saved_size;
    if (vfs::read_all("/etc/keymap", &saved_layout, &saved_size)) {
        if (saved_size >= 2 && saved_layout[0] == 'u' && saved_layout[1] == 's')
            keyboard::set_layout(keyboard::Layout::US);
        kfree(saved_layout);
    }
    {
        IrqGuard g;
        console::installer_shortcut(sys_info::live());console::set_desktop(true);console::pointer_enable();
    }
    if (sys_info::live()) {
        static users::User live{"live", true, "/"};
        for (;;) {
            kset_color(color::ORANGE);
            kprintf("\n  EnoaOS %s - instalacni a live system (bezi z RAM, zmeny se neukladaji)\n", sys_info::version());
            kreset_color();
            kprintf("  Napis ");
            kset_color(color::CYAN); kprintf("install"); kreset_color();
            kprintf(" pro instalaci na disk nebo aktualizaci existujici instalace.\n");
            users::login(live);
            session();
            users::logout();
        }
    }
    prelogin_update();
    slots::confirm_if_trial();               // the system came up: an update that was started is kept
    update_report::after_boot();             // an update that fell back to the previous version (opt-in report)
    intro_animation(false);                  // no personal greeting before authentication
    if (!users::configured()) { { IrqGuard g; console::show_terminal(true); } first_boot_setup(); }
    for (;;) {
        if (!users::configured()) {                  // read-only disk: emergency session
            static users::User root{"root", true, "/"};
            users::login(root);
        } else {
            kprintf("\n");
            while (!login_prompt()) {}
        }
        session();
        audio::stop();
        users::logout();
        {
            IrqGuard g;
            console::set_desktop(true);
            console::show_terminal(true);
            console::clear();
        }
        kprintf("\nOdhlaseno.\n");
    }
}

void session() {
    web_url[0]=0; back_count=0; browse_clipboard[0]=0;
    logout_requested = false;
    last_security_result=console::SecurityResult::NotScanned;
    wallpaper_entry=false;wallpaper_path[0]=0;wallpaper_decoder.reset();
    security_input[0]=0;security_decoder.reset();
    studio_project[0]=0;assistant_input[0]=assistant_reply[0]=0;assistant_confirm=false;assistant_decoder.reset();
    refresh_desktop();
    kprintf("\nEnoa Terminal - vlastni prikazovy radek EnoaOS\n");
    kprintf("\nNapis ");
    kset_color(color::CYAN); kprintf("help"); kreset_color();
    kprintf(" pro prikazy, ");
    kset_color(color::CYAN); kprintf("ls /bin"); kreset_color();
    kprintf(" pro programy.\n\n");

    if (console::desktop_enabled()) {
        kprintf("Ctrl+D / Esc: plocha, Ctrl+T: terminal, console: cela obrazovka.\n\n");
        // Keep installer instructions visible; installed sessions start on the desktop.
        if (!sys_info::live()) { IrqGuard g; console::show_terminal(false); }
    }

    char line[LINE_MAX];
    for (;;) {
        prompt();
        int length = read_line(line, LINE_MAX, false, true);
        if (length < 0) return; // logout selected in Start
        if (!length || !line[0]) continue;
        memcpy(history, line, LINE_MAX);
        const char* arg = split(line);
        bool found = false;
        for (auto& c : CMDS) if (!strcmp(line, c.name)) { c.fn(arg); found = true; break; }
        bool plain = strlen(line) < 40; for (const char* c = line; *c; c++) if (*c == '/') plain = false;
        if (!found && plain) {        // system tools and installed native applications
            char bin[vfs::PATH_MAX];
            if (process::resolve_program(line,cwd,bin,sizeof(bin))) {
                char cmd[LINE_MAX];
                ksnprintf(cmd, sizeof(cmd), "%s %s", line, arg);
                run_program(cmd, false);
                found = true;
            }
        }
        if (!found && !plain) {       // ./program, /path/program: run a file by path
            char path[vfs::PATH_MAX]; vfs::Inode node;
            if (vfs::normalize(cwd, line, path, sizeof(path)) && vfs::lookup(path, node) && !node.dir) {
                char cmd[LINE_MAX];
                ksnprintf(cmd, sizeof(cmd), "%s %s", line, arg);
                run_program(cmd, false);
                found = true;
            }
        }
        if (!found) err("  neznamy prikaz: %s\n", line);
        if (logout_requested) return;
        refresh_desktop();
    }
}

}
