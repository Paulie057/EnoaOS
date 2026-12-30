// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Desktop state: framebuffer, text grid, windows and per-app view state.
#include "../internal.h"

namespace desk {

// Milliseconds since boot from the kernel (or the simulator); 0 when there is no clock.
uint64_t uptime_ms(){return enoa_uptime_ms?enoa_uptime_ms():0;}

Cell grid[MAX_ROWS][MAX_COLS];
uint8_t*  fb;
uint32_t  fb_w, fb_h, fb_pitch;
bool      rgbx;
uint32_t  ncols, nrows;
      // whole screen in cells
uint32_t  cx, cy = 1;
        // cursor (row 0 = status bar)
uint32_t  fg = color::WHITE;
Esc       esc = Esc::None;
char      csi[48];
unsigned csi_len;
bool      ansi_fg_set, ansi_bold, ansi_reverse, wrap_pending, cursor_hidden;
uint32_t  ansi_fg, ansi_bg = 0xFFFFFFFF;
uint32_t  saved_cx, saved_cy = 1;
uint32_t  wall_top = color::BG, wall_bottom = color::BG;
bool      ready = false;
utf8::Decoder text_decoder;
bool      desktop = false, visible = true;
console::Overlay active_overlay = console::Overlay::None;
wm::Stack windows;
bool composing_terminal=false;
char terminal_title[32]="Enoa Terminal";
bool desktop_menu=false,panel_menu=false;
unsigned selection, settings_selection;
bool modal() {
    return active_overlay==Overlay::Login || active_overlay==Overlay::Update || active_overlay==Overlay::Wizard || active_overlay==Overlay::Startup;
}
Window window_for(Overlay o) {
    switch(o) {
    case Overlay::None: return Window::Terminal;
    case Overlay::Files: return Window::Files;
    case Overlay::Browser: return Window::Browser;
    case Overlay::Settings: return Window::Settings;
    case Overlay::Assistant: return Window::Assistant;
    case Overlay::Security: return Window::Security;
    case Overlay::Tasks: return Window::Tasks;
    case Overlay::Updates: return Window::Updates;
    default: return Window::None;
    }
}
void sync_focus() {
    desktop_menu=false;
    visible=windows.visible(Window::Terminal);
    switch(windows.focused()) {
    case Window::Files: active_overlay=Overlay::Files; break;
    case Window::Browser: active_overlay=Overlay::Browser; break;
    case Window::Settings: active_overlay=Overlay::Settings; selection=settings_selection; break;
    case Window::Assistant: active_overlay=Overlay::Assistant; break;
    case Window::Security: active_overlay=Overlay::Security; break;
    case Window::Tasks: active_overlay=Overlay::Tasks; break;
    case Window::Updates: active_overlay=Overlay::Updates; break;
    default: active_overlay=Overlay::None; break;
    }
}
void open_window(Window w) {
    windows.show(w);
    sync_focus();
}
wm::Placement placements[wm::CAPACITY];
Surface workspace(){return wm::work_area(int(fb_w),int(fb_h));}
Surface window_box(Window id){
    if(unsigned(id)>=wm::CAPACITY)return {};
    return placements[unsigned(id)].box(workspace());
}
Window drag=Window::None;
int grab_x,grab_y;
bool drag_restore=false;
   // dragging the title of a maximized or snapped window restores it
Surface drag_origin{};
wm::Snap snap_preview=wm::Snap::None;
void cancel_drag(){drag=Window::None;drag_restore=false;snap_preview=wm::Snap::None;}
Window resize_window=Window::None;
unsigned resize_mask=0;
int resize_x,resize_y;
Surface resize_origin{},resize_preview{};
void cancel_resize(){resize_window=Window::None;resize_mask=0;}
int minimum_width(Window id){return id==Window::Terminal?240:368;}
int minimum_height(Window id){
    switch(id){
    case Window::Terminal:return 96;
    case Window::Files:return 216;
    case Window::Browser:return 180;
    case Window::Settings:return 196;
    case Window::Assistant:return 196;
    case Window::Security:return 196;
    case Window::Tasks:return 196;
    case Window::Updates:return 232;
    default:return 96;
    }
}
unsigned files_width(){return unsigned(window_box(Window::Files).w);}
unsigned files_height(){return unsigned(window_box(Window::Files).h);}
char file_input[64];
bool file_editing,file_profile_home,file_trash_view,file_temp_view,file_icon_view;
console::FileRow file_rows[128];
unsigned file_count,file_selected,file_offset;
char file_path[256],file_preview[2048],file_message[96];
bool files_home=false;
console::FilesHome home_info{};
bool pointer_on=false,pointer_drawn=false,input_cz=true;
int mx,my,oldx,oldy;
uint8_t buttons;
uint32_t saved_pointer[16*22],painted_pointer[16*22];
char net_label[20]="Offline",clock_label[16]="--:-- UTC",date_label[16]="--.--.----";
bool wireless_detected=false,audio_ready=false;
console::TaskSnapshot task_snapshot{};
const char* browser_address="";
const char* browser_body="";
const char* browser_footer="";
bool browser_edit=false,more_lines=false;
unsigned browser_scroll=0;
char settings_layout[32], settings_wallpaper[32], settings_edition[32], settings_version[32];
bool personalization=false,wallpaper_edit=false;
char personal_desktop[32],personal_login[32],personal_message[96],personal_path[256];
wallpaper_bmp::Image desktop_image{},login_image{};
uint32_t login_top=0x0B3059,login_bottom=0x07192F;
char login_name[32], auth_message[128];
unsigned password_chars;
bool password_field;
uint32_t backdrop_scale_x, backdrop_scale_y;
uint32_t  view_x, view_y;
   // terminal text origin; row 0 is reserved
uint32_t  win_x, win_y, win_w, win_h;
char status_left[240], status_right[240];
const char* watermark_lines[2];
           // watermark lines
uint32_t  wm_x[2], wm_y[2];
  // pixel positions
uint32_t  wm_row0;

} // namespace desk
