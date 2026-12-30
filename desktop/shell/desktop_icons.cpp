// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Desktop shortcuts, desktop file icons and the desktop context menu.
#include "../internal.h"

namespace desk {

bool installer_available=false;
const char* shortcut_names[]={"Soubory","Terminál","Web","Nastavení","Studio","Instalace"};
console::FileRow desktop_items[console::DESKTOP_ITEMS_MAX]{},desktop_pending{};
unsigned desktop_count=0;
unsigned desktop_slots[console::DESKTOP_ITEMS_MAX]{};
int desktop_selected=-1,desktop_drag=-1,desktop_press_x,desktop_press_y;
bool desktop_dragging=false;
bool desktop_pending_valid=false;
Surface desktop_menu_box{};
void reset_desktop_items(){
    desktop_count=0;desktop_selected=desktop_drag=-1;desktop_dragging=false;desktop_pending_valid=false;desktop_menu=false;
}
Surface shortcut_box(unsigned i) {
    unsigned rows=(fb_h-24-PANEL_H)/88;
    if(!rows) rows=1;
    return {12+int(i/rows)*92,12+int(i%rows)*88,88,84};
}
unsigned desktop_capacity(){
    unsigned rows=(fb_h-24-PANEL_H)/88;
    if(!rows)rows=1;
    // Leave the memory widget and activation notice clear at larger modes.
    unsigned width=fb_w>=800?fb_w-260:fb_w;
    unsigned columns=width>=100?(width-8)/92:0;
    unsigned slots=rows*columns,base=5u+installer_available;
    return slots>base?slots-base:0;
}
int desktop_item_at(int x,int y){
    for(unsigned i=0;i<desktop_count;i++)
        if(desktop_slots[i]<desktop_capacity()&&shortcut_box(5u+installer_available+desktop_slots[i]).contains(x,y))return int(i);
    return -1;
}
void paint_desktop_items(){
    for(unsigned i=0;i<desktop_count;i++){
        if(desktop_slots[i]>=desktop_capacity())continue;
        auto b=shortcut_box(5u+installer_available+desktop_slots[i]);
        if(int(i)==desktop_selected)round_rect(b.x,b.y,b.w,b.h,8,0x456582,130);
        if(desktop_items[i].dir)app_icon(b.x+18,b.y+2,1,52);
        else{
            round_rect(b.x+25,b.y+4,38,48,5,0xD5E4F0);
            round_rect(b.x+29,b.y+8,30,40,3,0xA9C6DE);
            for(unsigned k=0;k<4;k++)console::fill_rect(b.x+34,b.y+16+k*7,20,2,0x426781);
        }
        // Decode and re-encode complete codepoints; never cut a UTF-8 byte sequence.
        char label[48]{};unsigned len=0,n=0;utf8::Decoder dec;
        const char* p=desktop_items[i].name;
        for(;*p && n<10;p++){
            uint32_t cp;if(!dec.feed(uint8_t(*p),cp))continue;
            if(n==9 && p[1]){label[len++]='.';n++;break;}
            char encoded[5]{};unsigned bytes=utf8::encode(cp,encoded);
            for(unsigned k=0;k<bytes;k++)label[len++]=encoded[k];
            ++n;
        }
        label[len]=0;
        int x=b.x+(b.w-int(n)*8)/2;
        scaled_text(x+1,b.y+61,label,0x162334,1);
        scaled_text(x,b.y+60,label,0xEEF4FF,1);
    }
}
void paint_desktop_menu(){
    if(!desktop_menu)return;
    auto b=desktop_menu_box;
    if(panel_menu){
        shadow(b.x,b.y,b.w,b.h);
        round_rect(b.x,b.y,b.w,b.h,12,0x82B5D9);
        round_rect(b.x+1,b.y+1,b.w-2,b.h-2,11,0xE9F3FB);
        const char* names[]={"Správce úloh","Nastavení"};
        const unsigned icons[]={9,2};
        for(unsigned i=0;i<2;i++){
            int y=b.y+6+i*38;
            unsigned fill=mx>=b.x+4&&mx<b.x+b.w-4&&my>=y&&my<y+36?0xB3D8F5:0xE9F3FB;
            round_rect(b.x+4,y,b.w-8,36,6,fill);
            app_icon(b.x+12,y+5,icons[i],26);
            text(b.x+48,y+10,names[i],0x183A56,fill);
        }
        return;
    }
    shadow(b.x,b.y,b.w,b.h);
    round_rect(b.x,b.y,b.w,b.h,9,0x324760);
    round_rect(b.x+1,b.y+1,b.w-2,b.h-2,8,0x162332);
    const char* names[]={"Otevřít plochu","Nová složka","Obnovit","Koš","Dočasné soubory"};
    for(unsigned i=0;i<5;i++){
        int y=b.y+6+i*30;
        if(mx>=b.x+4 && mx<b.x+b.w-4 && my>=y && my<y+28)
            round_rect(b.x+4,y,b.w-8,28,5,0x294D70);
        scaled_text(b.x+14,y+6,names[i],0xE2ECFA,1);
    }
}
int exposed_shortcut(int x,int y) {
    if(modal() || active_overlay==Overlay::Start || window_at(x,y)!=Window::None) return 0;
    for(unsigned i=0;i<5u+installer_available;i++)
        if(shortcut_box(i).contains(x,y)) return shortcut_keys[i];
    return 0;
}
void paint_shortcuts() {
    for(unsigned i=0;i<5u+installer_available;i++) {
        auto b=shortcut_box(i);
        app_icon(b.x+18,b.y+2,shortcut_icons[i],52);
        unsigned chars=glyph_count(shortcut_names[i]);
        int x=b.x+(b.w-int(chars)*8)/2;
        scaled_text(x+1,b.y+61,shortcut_names[i],0x162334,1);
        scaled_text(x,b.y+60,shortcut_names[i],0xEEF4FF,1);
    }
}

} // namespace desk
