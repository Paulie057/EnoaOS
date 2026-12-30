// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Enoa Web window.
#include "../internal.h"

namespace desk {

Surface browser_box() {
    return window_box(Window::Browser);
}
void paint_browser() {
    auto b=browser_box(); unsigned x=b.x,y=b.y,w=b.w,h=b.h;
    constexpr uint32_t bg=0xE9F3FB,bar=0xC9DFF0,field=0xF9FCFF;
    shadow(x,y,w,h);round_rect(x,y,w,h,12,bg);
    app_icon(x+12,y+5,4,23);text(x+44,y+8,"Enoa Web",0x183A56,bg);
    title_controls(x,y,w,Window::Browser);
    round_rect(x+10,y+36,40,33,7,bar);text(x+20,y+44,"<-",0x234760,bar);
    round_rect(x+56,y+36,w-122,33,7,browser_edit?0x72BBDA:bar);
    round_rect(x+57,y+37,w-124,31,6,field);
    const char* addr=browser_address; unsigned len=strlen(addr),cap=(w-144)/8;
    if(len>cap)addr+=len-cap;
    text(x+65,y+44,addr,0x183A56,field);
    round_rect(x+w-60,y+36,49,33,7,bar);text(x+w-51,y+44,"Jít",0x175B91,bar);
    unsigned columns=(w-40)/8,lines=(h-125)/18,row=0,col=0;
    utf8::Decoder dec;
    const char* t=browser_body;
    for(;*t && row<browser_scroll+lines;t++) {
        uint32_t cp; if(!dec.feed(uint8_t(*t),cp))continue;
        if(cp=='\n'){row++;col=0;continue;}
        if(col==columns){row++;col=0;}
        if(row>=browser_scroll && row<browser_scroll+lines) {
            char encoded[5]{};utf8::encode(cp,encoded);
            text(x+20+col*8,y+88+(row-browser_scroll)*18,encoded,0x24465F,bg);
        }
        col++;
    }
    more_lines=*t || (row>=browser_scroll+lines && col);
    console::fill_rect(x+1,y+h-35,w-2,1,bar);
    unsigned n=0,limit=(w-32)/8;char footer[128];
    while(browser_footer[n]&&n<limit&&n+1<sizeof(footer)){footer[n]=browser_footer[n];n++;}
    footer[n]=0;text(x+16,y+h-26,footer,0x4C6881,bg);
}

} // namespace desk

namespace console {
using namespace desk;

bool browser_can_scroll(){return more_lines;}
void show_browser(const char* address,const char* body,const char* footer,bool editing,unsigned scroll) {
    if(!desktop) return;
    browser_address=address;browser_body=body;browser_footer=footer;
    browser_edit=editing;browser_scroll=scroll;open_window(Window::Browser);
    repaint();
}

} // namespace console
