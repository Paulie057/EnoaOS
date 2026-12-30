// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Setup wizard screens.
#include "../internal.h"

namespace desk {

char wizard_app[40],wizard_title[128],wizard_value[256],wizard_action[32];
bool wizard_choices,wizard_palette;
int wizard_layout, wizard_theme, hovered_option=-1;
Surface wizard_box() {
    int w=fb_w>=740?700:int(fb_w)-24, h=fb_h>=530?430:int(fb_h)-32;
    return {(int(fb_w)-w)/2,(int(fb_h)-h)/2,w,h};
}
void paint_wizard() {
    auto b=wizard_box();
    constexpr unsigned bg=0x172638, card=0x25394D, bright=0xE8F4FF;
    unsigned accent=wizard_theme==1?0xDFA665:wizard_theme==2?0xAC9DE3:0x74D7CB;
    shadow(b.x,b.y,b.w,b.h);round_rect(b.x,b.y,b.w,b.h,16,bg);
    scaled_text(b.x+24,b.y+16,wizard_app,accent,1);
    scaled_text(b.x+24,b.y+46,wizard_title,bright,1);
    round_rect(b.x+20,b.y+78,b.w-40,44,8,card);
    if(wizard_layout>=0) {
        const char* forms[]={"Úvod","Panel","Galerie"};
        const char* colors[]={"Máta","Jantar","Levandule"};
        bool picking_theme=wizard_palette;
        int step=(b.w-40)/3;
        for(int i=0;i<3;i++) {
            bool selected=i==(picking_theme?wizard_theme:wizard_layout);
            unsigned tile=selected?0x39576A:card;
            round_rect(b.x+20+i*step,b.y+78,step-3,44,7,tile);
            text(b.x+32+i*step,b.y+92,picking_theme?colors[i]:forms[i],selected?accent:bright,tile);
        }
    } else if(wizard_choices) {
        text(b.x+32,b.y+92,"<",accent,card);
        text(b.x+b.w-44,b.y+92,">",accent,card);
    }
    unsigned cap=(b.w-122)/8;
    char value[96];unsigned n=0;
    while(wizard_value[n] && n<cap && n+1<sizeof(value)){value[n]=wizard_value[n];++n;}
    value[n]=0;if(wizard_layout<0)text(b.x+58,b.y+92,value,bright,card);
    if(wizard_layout>=0) {
        unsigned x=b.x+20,y=b.y+138,w=b.w-40,h=b.h-202;
        round_rect(x,y,w,h,7,0xF0F3F4);
        unsigned band=wizard_layout==1?w/3:w;
        round_rect(x,y,band,wizard_layout==1?h:h/3,6,accent);
        unsigned col=wizard_layout==1?x+band+12:x+16;
        unsigned top=wizard_layout==1?y+12:y+h/3+8;
        scaled_text(col,top,wizard_layout==2?"Moje projekty":"Moje stránka",0x21384C,1);
        if(h>=104) {
            scaled_text(x+12,y+10,"Portfolio",0x21384C,1);
            if(wizard_layout==2) {
                unsigned step=(w-32)/3;
                for(unsigned i=0;i<3;i++) {
                    unsigned left=col+i*step;
                    round_rect(left,top+24,step-8,34,6,0xFFFFFF);
                    char label[]="Projekt 1";label[8]=char('1'+i);
                    text(left+8,top+32,label,0x21384C,0xFFFFFF);
                }
            } else scaled_text(col,top+24,"Tady začíná můj projekt.",0x456071,1);
        }
    }
    text(b.x+24,b.y+b.h-37,"Esc",0xBED1DD,bg);
    round_rect(b.x+b.w-160,b.y+b.h-48,140,34,8,accent);
    text(b.x+b.w-146,b.y+b.h-39,wizard_action,0x122739,accent);
}

} // namespace desk

namespace console {
using namespace desk;

void wizard(const char* app,const char* title,const char* value,const char* action,bool choices,int layout,int theme,bool palette) {
    bool open=active_overlay==Overlay::Wizard;
    auto copy=[](auto& out,const char* in) {
        size_t n=strlen(in); if(n>=sizeof(out)) n=sizeof(out)-1;
        memcpy(out,in,n);out[n]=0;
    };
    copy(wizard_app,app);copy(wizard_title,title);copy(wizard_value,value);copy(wizard_action,action);
    wizard_choices=choices;
    wizard_layout=layout;wizard_theme=theme;wizard_palette=palette;active_overlay=Overlay::Wizard;
    if(open){hide_pointer();paint_wizard();draw_pointer();}else repaint();
}

} // namespace console
