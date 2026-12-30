// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Start menu.
#include "../internal.h"

namespace desk {

const char* launcher_labels[]={"Terminál","Soubory","Web","Nastavení","EnoaK","Studio","Ochrana","Úlohy"};
// Start menu (Windows-style): pinned apps, system shortcuts, then the signed-in
// user with sign-out and power at the bottom. Geometry is shared with the hit tests.
Surface launcher_tile(Surface b,unsigned i){
    if(launcher_dashboard()){
        int cw=(b.w-40-24)/4;
        return {b.x+20+int(i%4)*(cw+8),b.y+52+int(i/4)*98,cw,90};
    }
    int cw=(b.w-56)/4;
    return {b.x+16+int(i%4)*(cw+8),b.y+76+int(i/4)*94,cw,86};
}
Surface launcher_action(Surface b,unsigned i){
    if(launcher_dashboard())return {b.x+b.w-244+int(i)*114,b.y+b.h-50,106,36};
    int fw=(b.w-40)/2;
    return {b.x+16+int(i)*(fw+8),b.y+b.h-44,fw,28};
}
Surface launcher_quick(Surface b,unsigned i){
    int cw=(b.w-40-16)/3;
    return {b.x+20+int(i)*(cw+8),b.y+290,cw,52};
}
void paint_launcher_dashboard(){
    auto b=launcher_box();
    constexpr unsigned ink=0x102D43,muted=0x48627A;
    shadow(b.x,b.y,b.w,b.h);
    round_rect(b.x,b.y,b.w,b.h,14,0x9FD0F0,190);
    round_rect(b.x+1,b.y+1,b.w-2,b.h-2,13,0xE6F3FD,238);
    body_text(b.x+22,b.y+20,b.w-44,"Připnuté",ink);
    for(unsigned i=0;i<8;i++){
        auto t=launcher_tile(b,i);
        bool selected=selection==launcher_order[i];
        bool hot=pointer_on&&t.contains(mx,my);
        if(selected||hot)round_rect(t.x,t.y,t.w,t.h,10,selected?0x9CCBEF:0xF6FBFF,selected?235:200);
        app_icon(t.x+(t.w-44)/2,t.y+10,launcher_icons[i],44);
        int tw=body_width(launcher_labels[i]),inset=tw<t.w-8?(t.w-tw)/2:4;
        body_text(t.x+inset,t.y+62,t.w-inset-4,launcher_labels[i],ink);
    }
    body_text(b.x+22,b.y+258,b.w-44,"Systém",ink);
    const char* labels[]={"Nastavení","Správce úloh","Enoa Security"};
    const unsigned icons[]={2,9,8};
    for(unsigned i=0;i<3;i++){
        auto q=launcher_quick(b,i);
        bool selected=selection==launcher_quick_order[i],hot=pointer_on&&q.contains(mx,my);
        round_rect(q.x,q.y,q.w,q.h,10,selected?0x9CCBEF:hot?0xFFFFFF:0xF3F9FE,selected?235:215);
        app_icon(q.x+10,q.y+11,icons[i],30);
        body_text(q.x+50,q.y+16,q.w-58,labels[i],ink);
    }
    // footer: signed-in user, sign out, power
    int fy=b.y+b.h-64;
    console::fill_rect(b.x+1,fy,b.w-2,63,0xD4E8F7);
    console::fill_rect(b.x+1,fy,b.w-2,1,0xB4D2E8);
    round_rect(b.x+20,fy+14,36,36,18,0x2F7FB6);
    char initial[8]{};
    {utf8::Decoder dec;uint32_t cp=0;for(const char* p=login_name;*p;p++)if(dec.feed(uint8_t(*p),cp))break;
     if(cp>='a'&&cp<='z')cp-=32;if(!cp)cp='E';utf8::encode(cp,initial);}
    body_text(b.x+38-int(body_width(initial))/2,fy+22,24,initial,0xFFFFFF);
    body_text(b.x+66,fy+22,b.w-330,login_name[0]?login_name:"Uživatel",ink);
    for(unsigned i=0;i<2;i++){
        auto a=launcher_action(b,i);
        bool selected=selection==(i?3u:2u),hot=pointer_on&&a.contains(mx,my);
        round_rect(a.x,a.y,a.w,a.h,8,selected?0x9CCBEF:hot?0xFFFFFF:0xEAF4FC,240);
        const char* label=i?"Vypnout":"Odhlásit";
        unsigned tw=body_width(label);
        body_text(a.x+(a.w-tw)/2,a.y+9,a.w-16,label,i?0x8A2A1E:ink);
    }
    (void)muted;
}
void paint_start() {
 if(launcher_dashboard()){paint_launcher_dashboard();return;}
 if(launcher_spacious()){
    auto b=launcher_box();
    shadow(b.x,b.y,b.w,b.h);
    round_rect(b.x,b.y,b.w,b.h,20,0x74BCE5,180);
    round_rect(b.x+1,b.y+1,b.w-2,b.h-2,19,0xE2F1FC,246);
    app_icon(b.x+20,b.y+14,3,36);
    scaled_text(b.x+68,b.y+14,"EnoaOS",0x183A56,2);
    scaled_text(b.x+68,b.y+48,"Připnuté aplikace",0x4C6881,1);
    for(unsigned i=0;i<8;i++){
        auto t=launcher_tile(b,i);
        unsigned fill=selection==launcher_order[i]?0xB3D8F5:0xF5FAFF;
        round_rect(t.x,t.y,t.w,t.h,12,fill);
        app_icon(t.x+(t.w-42)/2,t.y+7,launcher_icons[i],42);
        text(t.x+(t.w-int(glyph_count(launcher_labels[i])*8))/2,t.y+60,launcher_labels[i],0x183A56,fill);
    }
    for(unsigned i=0;i<2;i++){auto a=launcher_action(b,i);unsigned fill=selection==(i?3u:2u)?0xB3D8F5:0xC9DFF0;round_rect(a.x,a.y,a.w,a.h,7,fill);text(a.x+12,a.y+6,i?"Vypnout":"Odhlásit",0x234760,fill);}
    return;
 }

 auto b=launcher_box();unsigned x=b.x,y=b.y,w=b.w;bool large=b.h>200;
 shadow(x,y,w,b.h);round_rect(x,y,w,b.h,18,0x31435E);round_rect(x+1,y+1,w-2,b.h-2,17,0x121E32);
 scaled_text(x+24,y+16,"EnoaOS",0xF1F6FF,large?2:1);
 menu_item(x+w-112,y+12,96,"EnoaK",6);
 menu_item(x+w-216,y+12,96,"Studio",7);
 if(large)text(x+24,y+52,"Aplikace",0x91A7C6,0x121E32);
 unsigned cy=y+(large?84:48),cw=(w-56)/4,ch=large?92:66;
 unsigned indices[]={0,4,5,1},icons[]={0,1,4,2};const char* labels[]={"Terminal","Soubory","Web","Nastaveni"};
 for(unsigned i=0;i<4;i++){unsigned xx=x+16+i*(cw+8);uint32_t bg=selection==indices[i]?0x2C466C:0x1B2B43;
 round_rect(xx,cy,cw,ch,10,bg);app_icon(xx+cw/2-20,cy+8,icons[i],40);
 if(large)text(xx+(cw-strlen(labels[i])*8)/2,cy+64,labels[i],0xDDEAFF,bg);
 else text(xx+(cw-strlen(labels[i])*8)/2,cy+48,labels[i],0xDDEAFF,bg);
 }
 unsigned fy=y+b.h-44,fw=(w-48)/3;
 menu_item(x+16,fy,fw,"Ochrana",8);
 menu_item(x+24+fw,fy,fw,"Odhlasit",2);
 menu_item(x+32+2*fw,fy,fw,"Vypnout",3);
}

} // namespace desk
