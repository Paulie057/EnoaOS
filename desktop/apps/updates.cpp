// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Aktualizace window.
#include "../internal.h"

namespace desk {

console::UpdateView update_view{};
// joins up to three strings (console.cpp is also built into host tests without the kernel printf)
void join3(char* out,unsigned cap,const char* a,const char* b,const char* c){
    unsigned n=0;
    const char* parts[3]={a,b,c};
    for(const char* p:parts)for(;p&&*p&&n+1<cap;p++)out[n++]=*p;
    out[n]=0;
}
Surface updates_button(Surface b,unsigned i){                 // 0 check, 1 download, 2 channel
    int bw=(b.w-48)/3;
    return {b.x+16+int(i)*(bw+8),b.y+b.h-44,bw,30};
}
bool update_button_enabled(unsigned i){
    const auto& v=update_view;
    if(v.busy)return false;
    if(i==1)return v.admin&&v.available[0]&&!v.staged[0];
    if(i==2)return v.admin;
    return true;
}
void paint_updates(){
    const auto b=window_box(Window::Updates);
    const auto& v=update_view;
    constexpr unsigned bg=0xE9F3FB,header=0xBFD9EE,card=0xF9FCFF,ink=0x183A56,muted=0x4C6881,good=0x176E65,warn=0x985520;
    shadow(b.x,b.y,b.w,b.h);round_rect(b.x,b.y,b.w,b.h,12,bg);
    console::fill_rect(b.x,b.y,b.w,32,header);
    app_icon(b.x+10,b.y+4,3,24);text(b.x+42,b.y+8,"Aktualizace EnoaOS",ink,header);
    title_controls(b.x,b.y,b.w,Window::Updates);
    int y=b.y+44;
    round_rect(b.x+16,y,b.w-32,74,8,card);
    text(b.x+28,y+8,"Nainstalovaná verze",muted,card);
    scaled_text(b.x+28,y+28,v.installed[0]?v.installed:"?",ink,2);
    int cx=b.x+b.w/2;
    text(cx,y+8,"Kanál",muted,card);
    char line[96];
    join3(line,sizeof line,v.track,v.custom?" (vlastní adresa)":"");
    text(cx,y+28,line,ink,card);
    join3(line,sizeof line,"Automaticky: ",!strcmp(v.policy,"off")?"vypnuto":!strcmp(v.policy,"auto")?"stáhnout":"jen oznámit");
    text(cx,y+48,line,muted,card);
    y+=86;
    const char* state;unsigned tint;
    if(v.staged[0]){join3(line,sizeof line,"EnoaOS ",v.staged," se nainstaluje při příštím startu");state=line;tint=good;}
    else if(v.available[0]){join3(line,sizeof line,"K dispozici EnoaOS ",v.available);state=line;tint=warn;}
    else {state="Žádná známá novější verze";tint=muted;}
    text(b.x+20,y,state,tint,bg);
    if(v.busy&&v.progress){
        round_rect(b.x+20,y+22,b.w-40,8,4,0xD5E2EB);
        round_rect(b.x+20,y+22,int((b.w-40)*int(v.progress>100?100:v.progress)/100),8,4,0x176B9B);
    }
    if(v.status[0])assistant_text(b.x+20,y+38,b.w-40,2,v.status,v.busy?good:ink,bg);
    if(v.notes[0]&&b.h>=320)assistant_text(b.x+20,y+82,b.w-40,3,v.notes,muted,bg);
    join3(line,sizeof line,"Klíč: ",v.key,v.report?" | hlášení výsledku: zapnuto":" | hlášení výsledku: vypnuto");
    text(b.x+20,b.y+b.h-66,line,muted,bg);
    const char* labels[]={"Zkontrolovat","Stáhnout","Změnit kanál"};
    for(unsigned i=0;i<3;i++){
        auto r=updates_button(b,i);
        bool on=update_button_enabled(i);
        unsigned fill=!on?0xD5E2EB:i==1?0x176B9B:0xC9DFF0;
        round_rect(r.x,r.y,r.w,r.h,6,fill);
        int tw=int(glyph_count(labels[i])*8);
        text(r.x+(r.w-tw)/2,r.y+7,labels[i],!on?muted:i==1?0xFFFFFF:ink,fill);
    }
}

} // namespace desk

namespace console {
using namespace desk;

void show_updates(const UpdateView& view){
    if(!desktop||modal())return;
    update_view=view;
    open_window(Window::Updates);repaint();
}
bool updates_visible(){return desktop&&windows.visible(Window::Updates);}

} // namespace console
