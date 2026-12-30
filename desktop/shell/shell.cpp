// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Shell API: Start, tray and status indicators, wallpapers, desktop items.
#include "../internal.h"

namespace console {
using namespace desk;

unsigned selected_item() { return selection; }
void toggle_start() {
    if (!desktop || modal()) return;
    desktop_menu=false;
    if(active_overlay==Overlay::Start)sync_focus();
    else {active_overlay=Overlay::Start; selection=0;launcher_phase=0;}
    repaint();
}
void set_tray(const char* date,bool wifi,bool audio){
    unsigned n=0;for(;date[n]&&n+1<sizeof(date_label);n++)date_label[n]=date[n];date_label[n]=0;
    wireless_detected=wifi;audio_ready=audio;
}
void select_item(unsigned index) {
    if (active_overlay == Overlay::None) return;
    selection = index % (active_overlay == Overlay::Start ? (launcher_spacious()?10:9) : (personalization_open()?4:2));
    if(active_overlay==Overlay::Settings) settings_selection=selection;
    repaint();
}
void set_wallpaper(uint32_t top, uint32_t bottom) {
    wall_top = top; wall_bottom = bottom;
    repaint();
}
void set_login_wallpaper(uint32_t top,uint32_t bottom){login_top=top;login_bottom=bottom;if(active_overlay==Overlay::Login)repaint();}
void set_wallpaper_image(bool login,const wallpaper_bmp::Image& image){
    (login?login_image:desktop_image)=image;repaint();
}
void set_watermark(const char* l1, const char* l2) {
    watermark_lines[0] = l1; watermark_lines[1] = l2;
    uint32_t old = wm_row0;
    layout_watermark();
    if (desktop) { repaint(); return; }
    if (!ready) return;
    uint32_t from = old < wm_row0 ? old : wm_row0;
    if (from < 1) from = 1;
    redraw_rows(from, nrows);
}
void set_status(const char* left, const char* right) {
    if (!ready) return;
    size_t i = 0;
    for (; left[i] && i + 1 < sizeof(status_left); i++) status_left[i] = left[i];
    status_left[i] = 0;
    i = 0;
    for (; right[i] && i + 1 < sizeof(status_right); i++) status_right[i] = right[i];
    status_right[i] = 0;
    if (modal()) return;
    if(desktop&&windows.visible(Window::Tasks)){repaint();return;}
    hide_pointer(); paint_status(); if(desktop)paint_tray(); draw_pointer();
}
void installer_shortcut(bool live){installer_available=live;}
void set_indicators(const char* net,const char* clock) {
    unsigned n=0;
    while(net[n] && n+1<sizeof(net_label)){net_label[n]=net[n];++n;} net_label[n]=0;
    n=0;while(clock[n] && n+1<sizeof(clock_label)){clock_label[n]=clock[n];++n;} clock_label[n]=0;
}
void set_input_layout(bool cz){if(input_cz==cz)return;input_cz=cz;if(ready&&active_overlay==Overlay::Login){repaint();}}
void set_desktop_items(const FileRow* rows,unsigned count){
    if(count>DESKTOP_ITEMS_MAX)count=DESKTOP_ITEMS_MAX;
    bool same=count==desktop_count;
    for(unsigned i=0;same&&i<count;i++)
        if(rows[i].dir!=desktop_items[i].dir || strcmp(rows[i].name,desktop_items[i].name))same=false;
    if(same)return;
    // Retain session placement for names that survive refresh.
    unsigned next[DESKTOP_ITEMS_MAX];bool used[256]{};
    for(unsigned i=0;i<count;i++){
        next[i]=256;
        for(unsigned j=0;j<desktop_count;j++){
            if(!strcmp(rows[i].name,desktop_items[j].name)&&rows[i].dir==desktop_items[j].dir&&desktop_slots[j]<256&&!used[desktop_slots[j]]){
                next[i]=desktop_slots[j];used[next[i]]=true;break;
            }
        }
    }
    for(unsigned i=0;i<count;i++)if(next[i]==256){
        unsigned slot=0;while(slot<256&&used[slot])++slot;
        next[i]=slot;if(slot<256)used[slot]=true;
    }
    desktop_count=count;
    for(unsigned i=0;i<count;i++){desktop_items[i]=rows[i];desktop_items[i].name[127]=0;desktop_slots[i]=next[i];}
    desktop_selected=desktop_drag=-1;desktop_dragging=false;desktop_pending_valid=false;desktop_menu=false;
    if(desktop)repaint();
}
bool take_desktop_item(FileRow& row){
    if(!desktop_pending_valid)return false;
    row=desktop_pending;desktop_pending_valid=false;return true;
}

} // namespace console
