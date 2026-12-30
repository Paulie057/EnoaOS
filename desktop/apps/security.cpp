// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Enoa Security window.
#include "../internal.h"

namespace desk {

console::SecurityResult security_result=console::SecurityResult::NotScanned;
char security_path[256]{};
Surface security_scan_button(Surface b){return {b.x+b.w-112,b.y+b.h-40,96,28};}
void paint_security(){
    const auto b=window_box(Window::Security);
    constexpr unsigned bg=0xE9F3FB,header=0xBFD9EE,card=0xD8E9F5,muted=0x4C6881;
    shadow(b.x,b.y,b.w,b.h);round_rect(b.x,b.y,b.w,b.h,12,bg);
    console::fill_rect(b.x,b.y,b.w,32,header);
    text(b.x+12,b.y+8,"Enoa Security",0x183A56,header);
    title_controls(b.x,b.y,b.w,Window::Security);
    const char* verdict="Zatím neproběhla kontrola";
    unsigned tint=muted;
    switch(security_result){
    case console::SecurityResult::TestMatch: verdict="Nalezena testovací signatura";tint=0x985520;break;
    case console::SecurityResult::NoKnownMatch: verdict="Bez známé shody (ne záruka)";break;
    case console::SecurityResult::Error: verdict="Kontrola nebyla dokončena";tint=0x985520;break;
    case console::SecurityResult::Scanning: verdict="Probíhá ruční kontrola...";tint=0x176E65;break;
    default:break;
    }
    const bool roomy=b.h>=320&&b.w>=500;
    if(roomy){
        scaled_text(b.x+20,b.y+48,"Přehled ochrany",0x183A56,2);
        round_rect(b.x+16,b.y+92,b.w-32,54,8,card);
        text(b.x+28,b.y+101,"OCHRANA V REÁLNÉM ČASE",muted,card);
        text(b.x+28,b.y+123,"Neaktivní - vývojová verze",0x985520,card);
        unsigned cw=(b.w-40)/2;
        round_rect(b.x+16,b.y+154,cw,54,8,card);
        round_rect(b.x+24+cw,b.y+154,cw,54,8,card);
        text(b.x+28,b.y+163,"Signatury",muted,card);
        text(b.x+28,b.y+185,"1 testovací SHA-512",0x24465F,card);
        text(b.x+36+cw,b.y+163,"Karanténa",muted,card);
        text(b.x+36+cw,b.y+185,"Není dostupná",0x985520,card);
        text(b.x+20,b.y+222,"Ruční kontrola souboru:",muted,bg);
        text(b.x+20,b.y+244,verdict,tint,bg);
    }else{
        text(b.x+16,b.y+44,"Ruční kontrola | vývojová verze",muted,bg);
        text(b.x+16,b.y+64,"Ochrana v reálném čase: neaktivní",0x985520,bg);
        text(b.x+16,b.y+84,"Signatury: 1 testovací SHA-512",0x24465F,bg);
        text(b.x+16,b.y+104,"Karanténa: není dostupná",0x985520,bg);
        text(b.x+16,b.y+124,verdict,tint,bg);
    }
    auto button=security_scan_button(b);
    int input_w=b.w-140;
    round_rect(b.x+16,button.y,input_w,28,5,0xF9FCFF);
    const char* p=security_path[0]?security_path:"Cesta k souboru";
    unsigned len=strlen(p),cap=unsigned(input_w-16)/8;
    if(len>cap){p+=len-cap;while((uint8_t(*p)&0xc0)==0x80)++p;}
    assistant_text(b.x+24,button.y+6,input_w-16,1,p,0x183A56,0xF9FCFF);
    unsigned fill=security_result==console::SecurityResult::Scanning?0xD5E2EB:0x176B9B;
    round_rect(button.x,button.y,button.w,button.h,5,fill);
    text(button.x+12,button.y+6,"Prověřit",security_result==console::SecurityResult::Scanning?0x4C6881:0xFFFFFF,fill);
}

} // namespace desk

namespace console {
using namespace desk;

void show_security(SecurityResult result,const char* path){
    if(!desktop)return;
    security_result=result;
    unsigned n=0;
    for(;path&&path[n]&&n+1<sizeof security_path;n++)security_path[n]=path[n];
    security_path[n]=0;
    open_window(Window::Security);repaint();
}

} // namespace console
