// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Settings and personalization windows.
#include "../internal.h"

namespace desk {

void paint_personalization(){
    auto b=window_box(Window::Settings);
    constexpr unsigned bg=0xE9F3FB,header=0xBFD9EE,ink=0x183A56,muted=0x4C6881;
    shadow(b.x,b.y,b.w,b.h);round_rect(b.x,b.y,b.w,b.h,12,bg);
    console::fill_rect(b.x,b.y,b.w,32,header);
    text(b.x+16,b.y+8,"Personalizace",ink,header);title_controls(b.x,b.y,b.w,Window::Settings);
    if(wallpaper_edit){
        text(b.x+16,b.y+42,"Cesta k obrázku BMP",ink,bg);
        round_rect(b.x+12,b.y+70,b.w-24,34,7,0xF9FCFF);
        const char* p=personal_path;unsigned n=strlen(p),cap=(b.w-48)/8;
        if(n>cap){p+=n-cap;while((uint8_t(*p)&0xc0)==0x80)++p;}
        assistant_text(b.x+24,b.y+79,b.w-48,1,p,ink,0xF9FCFF);
        assistant_text(b.x+16,b.y+116,b.w-32,2,"24bit BMP | max. 1920 × 1080 | Enter uložit",muted,bg);
    }else{
        const char* labels[]={"Plocha: další motiv","Přihlášení: další motiv","Plocha: vlastní BMP","Přihlášení: vlastní BMP"};
        for(unsigned i=0;i<4;i++){
            int y=b.y+36+i*30;unsigned fill=selection==i?0xB3D8F5:0xF9FCFF;
            round_rect(b.x+12,y,b.w-24,27,6,fill);
            text(b.x+22,y+5,labels[i],ink,fill);
            if(i<2&&b.w>=520)assistant_text(b.x+b.w-168,y+5,148,1,i?personal_login:personal_desktop,0x175B91,fill);
        }
    }
    assistant_text(b.x+16,b.y+b.h-23,b.w-32,1,personal_message[0]?personal_message:"Esc zpět | šipky a Enter",muted,bg);
}
void paint_settings() {
    if(personalization){paint_personalization();return;}
    auto box=window_box(Window::Settings);
    uint32_t x=box.x,y=box.y,w=box.w,h=box.h;
    constexpr unsigned APP_BG=0xE9F3FB;
    bool compact=h<232;
    unsigned first=compact?62:72,second=compact?112:136;
    shadow(x, y, w, h);
    round_rect(x, y, w, h, 12, 0xBFD9EE);
    text(x + 16, y + 8, "Nastavení EnoaOS", 0x183A56, 0xBFD9EE);
    title_controls(x,y,w,Window::Settings);
    console::fill_rect(x + 1, y + TITLE_H, w - 2, h - TITLE_H - 1, APP_BG);
    if(w>=500&&settings_version[0]){
        text(x+16,y+44,"EnoaOS",0x4C6881,APP_BG);
        text(x+80,y+44,settings_version,0x183A56,APP_BG);
        text(x+320,y+44,"Edice:",0x4C6881,APP_BG);
        text(x+384,y+44,settings_edition,0x183A56,APP_BG);
    }else{
        text(x + 16, y + 44, "Systém: EnoaOS | Edice:", 0x4C6881, APP_BG);
        text(x + 200, y + 44, settings_edition, 0x183A56, APP_BG);
    }
    round_rect(x+12,y+first,w-24,28,7,selection==0?0xB3D8F5:0xF9FCFF);
    text(x+24,y+first+6,"Klávesnice: přepnout CZ / US",0x234760,selection==0?0xB3D8F5:0xF9FCFF);
    text(x+28,y+first+30,settings_layout,0x175B91,APP_BG);
    round_rect(x+12,y+second,w-24,28,7,selection==1?0xB3D8F5:0xF9FCFF);
    text(x+24,y+second+6,"Personalizace: tapety",0x234760,selection==1?0xB3D8F5:0xF9FCFF);
    text(x+28,y+second+30,settings_wallpaper,0x175B91,APP_BG);
    unsigned third=compact?162:200;
    if(third+28<h){
        round_rect(x+12,y+third,w-24,28,7,selection==2?0xB3D8F5:0xF9FCFF);
        text(x+24,y+third+6,"Aktualizace systému",0x234760,selection==2?0xB3D8F5:0xF9FCFF);
    }
    if(third+56<h)text(x+16,y+third+40,"Šipky / Enter | Esc zpět",0x4C6881,APP_BG);
}

} // namespace desk

namespace console {
using namespace desk;

void show_settings(const char* layout, const char* wallpaper, const char* edition, const char* version) {
    if(personalization){personalization=false;wallpaper_edit=false;settings_selection=1;}
    if (!desktop) return;
    auto copy = [](char* dst, const char* src) {
        unsigned i = 0; for (; src[i] && i < 31; i++) dst[i] = src[i]; dst[i] = 0;
    };
    copy(settings_layout, layout); copy(settings_wallpaper, wallpaper); copy(settings_edition, edition); copy(settings_version, version);
    if(!windows.opened(Window::Settings)) settings_selection=0;
    open_window(Window::Settings);
    repaint();
}
void show_personalization(const char* desktop_theme,const char* login_theme,const char* message,const char* path){
    if(!desktop||modal())return;
    if(!personalization)settings_selection=0;
    personalization=true;wallpaper_edit=path!=nullptr;
    auto copy=[](char* d,unsigned cap,const char* s){unsigned n=0;for(;s&&s[n]&&n+1<cap;n++)d[n]=s[n];d[n]=0;};
    copy(personal_desktop,sizeof personal_desktop,desktop_theme);
    copy(personal_login,sizeof personal_login,login_theme);
    copy(personal_message,sizeof personal_message,message);
    copy(personal_path,sizeof personal_path,path);
    open_window(Window::Settings);repaint();
}
bool personalization_open(){return active_overlay==Overlay::Settings&&personalization;}

} // namespace console
