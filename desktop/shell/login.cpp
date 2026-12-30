// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Sign-in screen and staged-update splash.
#include "../internal.h"

namespace desk {

void paint_login_dashboard(){
    unsigned w=fb_w*41/100,h=fb_h*74/100,x=(fb_w-w)/2,y=(fb_h-h)/2;
    unsigned center=fb_w/2;
    shadow(x,y,w,h);
    round_rect(x,y,w,h,34,0xC8F6FF,190);
    round_rect(x+1,y+1,w-2,h-2,33,0x306C9F,166);
    auto label=[&](unsigned yy,const char* text,uint32_t color){
        unsigned tw=body_width(text);
        unsigned left=tw<w-32?center-tw/2:x+16;
        body_text(left,yy,w-32-(left-x-16),text,color);
    };
    app_icon(center-105,y+28,3,48);
    display_text(center-46,y+38,160,"EnoaOS",0xFFFFFF);
    display_text(center-64,y+94,200,"Vítej zpět",0xFFFFFF);
    label(y+123,"Přihlášení do EnoaOS",0xDCEFFF);
    int ay=y+214,r=48;
    for(int dy=-r;dy<=r;dy++)for(int dx=-r;dx<=r;dx++){
        int d=dx*dx+dy*dy;
        if(d>r*r)continue;
        unsigned c=d>(r-2)*(r-2)?0xD5F6FF:mix(0x398DDD,0x18477E,unsigned(dy+r),2*r);
        console::fill_rect(center+dx,ay+dy,1,1,c);
    }
    for(int dy=-12;dy<=12;dy++)for(int dx=-12;dx<=12;dx++)
        if(dx*dx+dy*dy<=144)console::fill_rect(center+dx,ay-12+dy,1,1,0xE8F7FF);
    round_rect(center-24,ay+7,48,25,12,0xE8F7FF);
    label(y+278,login_name[0]?login_name:"Uživatelský účet",0xF2FAFF);
    unsigned fx=x+48,fw=w-96,fy=y+320;
    round_rect(fx,fy,fw,46,13,0xC0E9FF,210);
    round_rect(fx+1,fy+1,fw-2,44,12,0x214D79,175);
    if(password_field){
        char mask[30];unsigned n=password_chars<28?password_chars:28;
        for(unsigned i=0;i<n;i++)mask[i]='*';mask[n]=0;
        body_text(fx+18,fy+13,fw-36,n?mask:"Heslo",0xF0FAFF);
    }else body_text(fx+18,fy+13,fw-36,login_name[0]?login_name:"Uživatelské jméno",0xF0FAFF);
    round_rect(fx,fy+62,fw,48,13,0x9CEAFF,210);
    round_rect(fx+1,fy+63,fw-2,46,12,0x087BD0,235);
    label(fy+76,password_field?"Enter: Přihlásit":"Enter: Pokračovat",0xFFFFFF);
    label(fy+125,auth_message,0xE4F5FF);
    label(y+h-37,input_cz?"CZ QWERTZ | Ctrl+Alt+U: US":"US QWERTY | Ctrl+Alt+C: CZ",0xD2EAFF);
}
void paint_auth() {
    if(active_overlay==console::Overlay::Login&&fb_w>=1000&&fb_h>=700){paint_login_dashboard();return;}
    uint32_t center = fb_w / 2;
    bool large = fb_w >= 800 && fb_h >= 600;
    uint32_t w = large ? 480 : fb_w - 32;
    uint32_t h = large ? 380 : 252;
    uint32_t x = center - w / 2, y = fb_h > h ? (fb_h - h) / 2 : 0;
    shadow(x, y, w, h);
    round_rect(x, y, w, h, 24, 0x90CDEA,170);
    round_rect(x + 1, y + 1, w - 2, h - 2, 23, 0x163D61,218);
    auto centered = [&](uint32_t yy, const char* label, uint32_t color, unsigned scale) {
        uint32_t length = 0; utf8::Decoder decoder;
        for (const char* p = label; *p; p++) { uint32_t cp; if (decoder.feed((uint8_t)*p, cp)) length++; }
        // Keep long translated messages within the card at all supported sizes.
        if (length * CW * scale > w - 32) scale = 1;
        uint32_t left = length * CW * scale < w - 24 ? center - length * CW * scale / 2 : x + 12;
        scaled_text(left, yy, label, color, scale);
    };
    if (active_overlay == console::Overlay::Update) {
        centered(y + (large ? 72 : 30), "EnoaOS", 0xFFFFFF, large ? 3 : 2);
        centered(y + (large ? 152 : 98), auth_message, 0xC0CDE4, 1);
        uint32_t bar = w - 80;
        round_rect(x + 40, y + (large ? 206 : 142), bar, 6, 3, 0x263855);
        round_rect(x + 40, y + (large ? 206 : 142), bar / 3, 6, 3, 0x80B9FF);
        centered(y + (large ? 260 : 184), "Nevypinejte pocitac.", 0x98AECB, 1);
        return;
    }
    if(large)centered(y+20,"EnoaOS | Přihlášení",0xD6EEFF,1);
    uint32_t avatar_y = y + (large ? 94 : 38);
    int radius = large ? 34 : 24;
    for (int dy = -radius; dy <= radius; dy++) for (int dx = -radius; dx <= radius; dx++)
        if (dx * dx + dy * dy <= radius * radius)
            console::fill_rect(center + dx, avatar_y + dy, 1, 1, mix(0x689DFF, 0x7B60CA, (dy + radius), radius * 2));
    // User silhouette instead of a terminal prompt icon.
    for (int dy = -9; dy <= 9; dy++) for (int dx = -9; dx <= 9; dx++)
        if (dx*dx + dy*dy <= 81) console::fill_rect(center + dx, avatar_y - 8 + dy, 1, 1, 0xF2F6FF);
    round_rect(center - 18, avatar_y + 5, 36, 16, 8, 0xF2F6FF);
    centered(y + (large ? 144 : 74), login_name[0] ? login_name : "Vítejte v EnoaOS", 0xFFFFFF, large ? 2 : 1);
    uint32_t field_y = y + (large ? 204 : 108), field_x = x + 32, field_w = w - 64;
    round_rect(field_x, field_y, field_w, 44, 7, 0x263751);
    console::fill_rect(field_x + 8, field_y + 42, field_w - 16, 2, 0x8ABFFF);
    if (password_field) {
        char mask[30]; unsigned n = password_chars < 28 ? password_chars : 28;
        for (unsigned i = 0; i < n; i++) mask[i] = '*'; mask[n] = 0;
        text(field_x + 16, field_y + 14, n ? mask : "Heslo", n ? 0xFFFFFF : 0x9CAFCB, 0x263751);
    } else text(field_x + 16, field_y + 14, login_name[0] ? login_name : "Uzivatelske jmeno", 0xFFFFFF, 0x263751);
    if(large){
        round_rect(field_x,field_y+58,field_w,34,9,0x285F91);
        centered(field_y+67,password_field?"Enter: přihlásit":"Enter: pokračovat",0xF0FAFF,1);
        centered(field_y+104,auth_message,0xD0E8F7,1);
    }else centered(field_y + 66, auth_message, 0xB8C9DE, 1);
    centered(y + h - 34, input_cz?"CZ QWERTZ | Ctrl+Alt+U: US":"US QWERTY | Ctrl+Alt+C: CZ", 0x8ABFFF, 1);
}

} // namespace desk

namespace console {
using namespace desk;

void show_login(const char* username, unsigned chars, bool secret, const char* message) {
    bool existing = desktop && active_overlay == Overlay::Login;
    // Never expose the previous account's retained windows after login.
    if(!existing) { windows.reset(); switcher=false; peek_count=0; title_hover=-1; sync_focus(); settings_selection=0;personalization=wallpaper_edit=false;personal_path[0]=0; assistant_question[0]=assistant_answer[0]=0;file_icon_view=false;cancel_drag();cancel_resize();reset_desktop_items();
        if(desktop){reset_placements();terminal_geometry(true);}
    }
    unsigned i = 0; for (; username[i] && i < sizeof(login_name) - 1; i++) login_name[i] = username[i]; login_name[i] = 0;
    i = 0; for (; message[i] && i < sizeof(auth_message) - 1; i++) auth_message[i] = message[i]; auth_message[i] = 0;
    password_chars = chars; password_field = secret;
    active_overlay = Overlay::Login;
    repaint();
}
void show_startup(bool welcome,unsigned frame){
    if(!desktop||!ready)return;
    cancel_drag();cancel_resize();desktop_menu=false;
    startup_welcome=welcome;
    startup_frame=frame<STARTUP_FRAMES?frame:STARTUP_FRAMES-1;
    active_overlay=Overlay::Startup;
    repaint();
}
void show_update(const char* message) {
    unsigned i = 0; for (; message[i] && i < sizeof(auth_message) - 1; i++) auth_message[i] = message[i]; auth_message[i] = 0;
    active_overlay = Overlay::Update;
    repaint();
}

} // namespace console
