// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Alt+Tab window switcher.
#include "../internal.h"

namespace desk {

// Alt+Tab: windows in most-recently-used order (visible top-down, then minimized).
bool switcher=false;
Window switch_list[wm::CAPACITY];
unsigned switch_count,switch_index;
unsigned window_icon(Window w){
    switch(w){case Window::Terminal:return 0;case Window::Files:return 1;case Window::Browser:return 4;
    case Window::Settings:return 2;case Window::Assistant:return 7;case Window::Security:return 8;
    case Window::Tasks:return 9;default:return 3;}
}
const char* window_label(Window w){
    switch(w){case Window::Terminal:return terminal_title;case Window::Files:return "Soubory";case Window::Browser:return "Web";
    case Window::Settings:return "Nastavení";case Window::Assistant:return "EnoaK";case Window::Security:return "Ochrana";
    case Window::Tasks:return "Správce úloh";default:return "Aktualizace";}
}
void build_switch_list(){
    switch_count=0;
    for(unsigned i=windows.count();i>0;i--)switch_list[switch_count++]=windows.at(i-1);
    for(unsigned w=0;w<unsigned(Window::None);w++)
        if(windows.opened(Window(w))&&!windows.visible(Window(w)))switch_list[switch_count++]=Window(w);
}
void paint_switcher(){
    if(!switcher||!switch_count)return;
    constexpr int cell=132;
    int w=int(switch_count)*cell+24,h=150;
    if(w>int(fb_w)-16)w=int(fb_w)-16;
    int x=(int(fb_w)-w)/2,y=(int(fb_h)-TASKBAR_H-h)/2;
    shadow(x,y,w,h);
    round_rect(x,y,w,h,14,0x6E9CC0,170);
    round_rect(x+1,y+1,w-2,h-2,13,0x112437,232);
    unsigned fit=unsigned((w-24)/cell);
    unsigned first=switch_index>=fit?switch_index-fit+1:0;
    for(unsigned i=first;i<switch_count&&i<first+fit;i++){
        int cx=x+12+int(i-first)*cell;
        if(i==switch_index){round_rect(cx+4,y+12,cell-8,h-24,10,0x7DD3FC,70);round_rect(cx+4,y+12,cell-8,2,1,0x7DD3FC);}
        app_icon(cx+(cell-56)/2,y+26,window_icon(switch_list[i]),56);
        const char* label=window_label(switch_list[i]);
        int tw=int(body_width(label));if(tw>cell-12)tw=cell-12;
        body_text(cx+(cell-tw)/2,y+100,cell-12,label,0xEEF6FC);
    }
}

} // namespace desk
