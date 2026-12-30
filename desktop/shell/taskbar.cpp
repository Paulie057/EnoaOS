// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Taskbar: Start button, app buttons, tray.
#include "../internal.h"

namespace desk {

unsigned launcher_phase=MOTION_STEPS;
const TaskApp TASK_APPS[]={
    {"Soubory",1,28,Window::Files,true},
    {"Terminál",0,20,Window::Terminal,true},
    {"Web",4,2,Window::Browser,true},
    {"Studio",5,5,Window::None,true},
    {"Nastavení",2,30,Window::Settings,false},
    {"EnoaK",7,console::AssistantOpen,Window::Assistant,false},
    {"Ochrana",8,console::SecurityOpen,Window::Security,false},
    {"Správce úloh",9,console::TasksOpen,Window::Tasks,false},
    {"Aktualizace",3,console::UpdatesOpen,Window::Updates,false},
};
bool task_running(const TaskApp& a){return a.win!=Window::None&&windows.opened(a.win);}
bool task_focused(const TaskApp& a){
    return a.win!=Window::None&&active_overlay!=Overlay::Start&&windows.focused()==a.win;
}
Surface dock_box(){return {0,int(fb_h)-TASKBAR_H,int(fb_w),TASKBAR_H};}
Surface tray_desktop(){return {int(fb_w)-8,int(fb_h)-TASKBAR_H,8,TASKBAR_H};}
Surface tray_clock(){return {int(fb_w)-8-92,int(fb_h)-TASKBAR_H,88,TASKBAR_H};}
Surface tray_lang(){auto c=tray_clock();return {c.x-40,c.y,38,TASKBAR_H};}
Surface tray_net(){auto l=tray_lang();int w=fb_w>=900?116:40;return {l.x-w-2,l.y,w,TASKBAR_H};}
Surface task_slot(unsigned i){return {START_W+int(i)*TASK_W,int(fb_h)-TASKBAR_H,TASK_W,TASKBAR_H};}
// Pinned apps, then every other app that has a window; limited to the free width.
unsigned task_items(unsigned* out){
    unsigned n=0,room=unsigned(tray_net().x>START_W?(tray_net().x-START_W)/TASK_W:0);
    for(unsigned i=0;i<TASK_APP_COUNT&&n<room;i++)
        if(TASK_APPS[i].pinned||task_running(TASK_APPS[i]))out[n++]=i;
    return n;
}
int dock_hit(int x, int y) {
    if(!dock_box().contains(x,y))return TaskNone;
    if(x<START_W)return TaskStart;
    if(tray_desktop().contains(x,y))return TaskDesktop;
    if(tray_clock().contains(x,y))return TaskClock;
    if(tray_lang().contains(x,y))return TaskLang;
    if(tray_net().contains(x,y))return TaskNet;
    unsigned list[TASK_APP_COUNT],n=task_items(list);
    for(unsigned i=0;i<n;i++)if(task_slot(i).contains(x,y))return TaskItem+int(i);
    return TaskBar;
}
bool launcher_spacious(){return fb_w>=640&&fb_h>=500;}
bool launcher_dashboard(){return launcher_spacious();}
Surface launcher_box(){
    int w,h;
    if(launcher_spacious()){w=fb_w>=700?640:int(fb_w)-16;h=int(fb_h)-TASKBAR_H-16;if(h>432)h=432;}
    else{w=int(fb_w)-16;h=188;}
    int y=int(fb_h)-TASKBAR_H-8-h+int(MOTION_STEPS-launcher_phase)*3;
    if(y<0)y=0;
    return {8,y,w,h};
}
// Glass strip behind the taskbar: the wallpaper tinted dark blue, with a light top edge.
void taskbar_backdrop(unsigned x0,unsigned x1){
    if(x1>fb_w)x1=fb_w;
    const unsigned top=fb_h-TASKBAR_H;
    for(unsigned y=top;y<fb_h;y++){
        auto* line=line_ptr(y);
        for(unsigned x=x0;x<x1;x++)line[x]=px(mix(wallpaper_pixel(x,y,false),0x0C2238,206,255));
    }
    for(unsigned x=x0;x<x1;x++){auto* p=line_ptr(top)+x;*p=px(mix(unpx(*p),0x6FA6CF,150,255));}
}
void taskbar_hover(Surface r,bool on,unsigned alpha){
    if(on)round_rect(r.x+3,r.y+5,r.w-6,r.h-10,6,0xA9D4F5,alpha);
}
void paint_tray(){
    if(!desktop||modal())return;
    auto net=tray_net();
    taskbar_backdrop(net.x,fb_w);
    const int hover=pointer_on?dock_hit(mx,my):TaskNone;
    constexpr unsigned ink=0xEEF6FC,muted=0xB4CCE0;
    // network: small monitor glyph, coloured when a link is up
    taskbar_hover(net,hover==TaskNet);
    const bool up=strcmp(net_label,"Offline")!=0;
    const unsigned signal=up?0x74DCC0:0x93A6B8;
    int gx=net.x+(fb_w>=900?10:12),gy=net.y+17;
    console::fill_rect(gx,gy,16,11,signal);console::fill_rect(gx+2,gy+2,12,7,0x10283E);
    console::fill_rect(gx+6,gy+11,4,2,signal);console::fill_rect(gx+3,gy+13,10,1,signal);
    if(fb_w>=900)body_text(gx+24,net.y+15,net.w-40,net_label,ink);
    auto lang=tray_lang();
    taskbar_hover(lang,hover==TaskLang);
    const char* code=input_cz?"CZ":"US";
    body_text(lang.x+(lang.w-int(body_width(code)))/2,lang.y+15,lang.w,code,ink);
    auto clock=tray_clock();
    taskbar_hover(clock,hover==TaskClock);
    body_text(clock.x+(clock.w-int(body_width(clock_label)))/2,clock.y+5,clock.w,clock_label,ink);
    body_text(clock.x+(clock.w-int(body_width(date_label)))/2,clock.y+25,clock.w,date_label,muted);
    auto edge=tray_desktop();
    console::fill_rect(edge.x,edge.y+10,1,edge.h-20,0x52708A);
    if(hover==TaskDesktop)round_rect(edge.x+2,edge.y+4,5,edge.h-8,2,0xA9D4F5,60);
    (void)wireless_detected;(void)audio_ready;
}
void paint_dock() {
    auto bar=dock_box();
    taskbar_backdrop(0,fb_w);
    const int hover=pointer_on?dock_hit(mx,my):TaskNone;
    const bool start_open=active_overlay==Overlay::Start;
    Surface start{0,bar.y,START_W,TASKBAR_H};
    taskbar_hover(start,start_open||hover==TaskStart,start_open?75:40);
    app_icon(start.x+(start.w-30)/2,start.y+9,3,30);
    unsigned list[TASK_APP_COUNT],n=task_items(list);
    for(unsigned i=0;i<n;i++){
        const auto& a=TASK_APPS[list[i]];
        auto r=task_slot(i);
        const bool run=task_running(a),focus=task_focused(a);
        taskbar_hover(r,focus||hover==TaskItem+int(i),focus?62:40);
        app_icon(r.x+(r.w-28)/2,r.y+9,a.icon,28);
        if(run)round_rect(r.x+r.w/2-(focus?9:3),r.y+r.h-7,focus?18:6,3,1,focus?0x7DD3FC:0xA9BCCD);
    }
    paint_tray();
    // tooltip above the hovered taskbar button
    const char* tip=nullptr;Surface anchor{};
    if(hover>=TaskItem&&hover<TaskItem+int(n)){tip=TASK_APPS[list[hover-TaskItem]].label;anchor=task_slot(hover-TaskItem);}
    else if(hover==TaskStart&&!start_open){tip="Start";anchor=start;}
    else if(hover==TaskDesktop){tip="Zobrazit plochu";anchor=tray_desktop();}
    if(tip){
        int w=int(body_width(tip))+20,x=anchor.x+anchor.w/2-w/2;
        if(x<4)x=4;
        if(x+w>int(fb_w)-4)x=int(fb_w)-4-w;
        round_rect(x,bar.y-34,w,28,6,0x6E9CC0,150);
        round_rect(x+1,bar.y-33,w-2,26,5,0x14283B,235);
        body_text(x+10,bar.y-28,w-20,tip,0xF1F5F9);
    }
}

} // namespace desk
