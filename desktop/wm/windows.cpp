// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Window management API: focus, minimize, maximize, close, shortcuts.
#include "../internal.h"

namespace console {
using namespace desk;

void repaint() {
    if (!ready) return;
    hide_pointer();
    if (desktop) { paint_desktop(); draw_pointer(); return; }
    for (uint32_t y = CH; y < fb_h; y++) {
        uint32_t p = px(bg_at(y));
        auto* line = line_ptr(y);
        for (uint32_t x = 0; x < fb_w; x++) line[x] = p;
    }
    redraw_rows(1, nrows);
    paint_status();
}
void set_desktop(bool enabled) {
    // The desktop requires enough room for the title, panel and two text rows.
    enabled = enabled && fb_w >= 400 && fb_h >= 300;
    if (desktop == enabled) { show_terminal(true); return; }
    desktop = enabled; cancel_drag();cancel_resize(); windows.reset(); open_window(Window::Terminal);
    layout();
    clear();
}
bool desktop_enabled() { return desktop; }
bool terminal_visible() { return !desktop || (visible && active_overlay == Overlay::None); }
void set_terminal_title(const char* title){
    unsigned i=0;for(;title&&title[i]&&i<sizeof(terminal_title)-1;i++)terminal_title[i]=title[i];
    terminal_title[i]=0;if(desktop)repaint();
}
void show_terminal(bool show) {
    if (!desktop) return;
    desktop_menu=false;
    if(show) open_window(Window::Terminal);
    else { windows.minimize_all(); sync_focus(); }
    repaint();
}
bool activate_window(Overlay app) {
    if(!desktop || modal() || !windows.activate(window_for(app))) return false;
    sync_focus(); repaint(); return true;
}
void minimize_focused() {
    if(!desktop || modal()) return;
    if(active_overlay!=Overlay::Start) windows.minimize(windows.focused());
    sync_focus(); repaint();
}
void toggle_maximize_focused() {
    if(!desktop || modal() || active_overlay==Overlay::Start) return;
    auto id=windows.focused();
    if(id==Window::None)return;
    placements[unsigned(id)].toggle();cancel_drag();cancel_resize();
    if(id==Window::Terminal)terminal_geometry(true);
    if(id==Window::Files)update_file_page();
    repaint();
}
void close_focused() {
    if(!desktop || modal()) return;
    if(active_overlay!=Overlay::Start) windows.close(windows.focused());
    sync_focus(); repaint();
}
Overlay overlay() { return active_overlay; }
bool dismiss_context_menu(){
    if(!desktop_menu)return false;
    desktop_menu=false;repaint();return true;
}
int wm_command(uint32_t k){
    if(!ready||!desktop||modal())return 0;
    if(k==keyboard::KEY_WM_FILES)return 28;
    if(k==keyboard::KEY_WM_SWITCH||k==keyboard::KEY_WM_SWITCH_BACK){
        if(!switcher){
            if(active_overlay==Overlay::Start)sync_focus();
            desktop_menu=false;build_switch_list();
            if(!switch_count)return 0;
            switcher=true;switch_index=0;
        }
        bool back=k==keyboard::KEY_WM_SWITCH_BACK;
        switch_index=(switch_index+(back?switch_count-1:1))%switch_count;
        repaint();return 0;
    }
    if(k==keyboard::KEY_WM_SWITCH_DONE){
        if(!switcher)return 0;
        switcher=false;
        if(switch_index<switch_count){open_window(switch_list[switch_index]);peek_count=0;}
        repaint();return 0;
    }
    if(k==keyboard::KEY_WM_DESKTOP){
        desktop_menu=false;
        if(windows.count()){for(unsigned i=0;i<windows.count();i++)peek_saved[i]=windows.at(i);peek_count=windows.count();windows.minimize_all();}
        else{for(unsigned i=0;i<peek_count;i++)if(windows.opened(peek_saved[i]))windows.show(peek_saved[i]);peek_count=0;}
        sync_focus();repaint();return 0;
    }
    if(active_overlay==Overlay::Start){
        if(k==keyboard::KEY_WM_CLOSE){sync_focus();repaint();}
        return 0;
    }
    auto id=windows.focused();
    if(id==Window::None)return 0;
    if(k==keyboard::KEY_WM_CLOSE){close_focused();return 0;}
    auto& p=placements[unsigned(id)];
    if(k==keyboard::KEY_WM_MAXIMIZE){if(!p.maximized)p.snap(wm::Snap::Top);}
    else if(k==keyboard::KEY_WM_RESTORE){if(!p.arranged()){minimize_focused();return 0;}p.toggle();}
    else if(k==keyboard::KEY_WM_SNAP_LEFT||k==keyboard::KEY_WM_SNAP_RIGHT){
        auto zone=k==keyboard::KEY_WM_SNAP_LEFT?wm::Snap::Left:wm::Snap::Right;
        if(workspace().w/2<minimum_width(id))return 0;
        // Win+Left on a window snapped right (and vice versa) brings it back to normal.
        if((p.snapped==wm::Snap::Left&&zone==wm::Snap::Right)||(p.snapped==wm::Snap::Right&&zone==wm::Snap::Left))p.toggle();
        else p.snap(zone);
    }else return 0;
    cancel_drag();cancel_resize();
    if(id==Window::Terminal)terminal_geometry(true);
    if(id==Window::Files)update_file_page();
    repaint();return 0;
}
bool animation_pending(){
    if(!ready||!desktop||modal())return false;
    return active_overlay==Overlay::Start&&launcher_phase<MOTION_STEPS;
}
void animation_tick(){
    if(!ready||!desktop||modal())return;
    if(active_overlay==Overlay::Start&&launcher_phase<MOTION_STEPS){++launcher_phase;repaint();}
}

} // namespace console
