// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
//
// Shared state and helpers of the Enoa desktop (docs/DESKTOP_ARCHITECTURE.md).
// Every desktop/*.cpp file includes this; nothing outside desktop/ should.
#pragma once
#include "../kernel/drivers/console.h"
#include "wm/window_stack.h"
#include "wm/window_geometry.h"
#include "../kernel/drivers/keymap.h"
#include "../kernel/lib/string.h"
#include "../kernel/lib/print.h"
#include "../common/utf8.h"
#include "../common/profile.h"

extern "C" uint64_t enoa_uptime_ms() __attribute__((weak));

namespace desk {

uint64_t uptime_ms();
extern const uint8_t FONT[425][16];
extern const uint8_t UI_FONT[425][128];
struct DisplayGlyph { uint8_t advance; uint8_t mask[24*26]; };
extern const DisplayGlyph DISPLAY_FONT[425];
extern const DisplayGlyph BODY_FONT[425];
constexpr uint32_t CW = 8, CH = 16;
constexpr uint32_t MAX_COLS = 240, MAX_ROWS = 100;
   // up to 1920x1600
constexpr uint32_t DEFAULT_BG = 0xFFFFFFFF;
     // the wallpaper / terminal background shows through
struct Cell { uint32_t c; uint32_t fg; uint32_t bg = DEFAULT_BG; };
extern Cell grid[100][240];
extern uint8_t * fb;
extern uint32_t fb_w;
extern uint32_t fb_h;
extern uint32_t fb_pitch;
extern bool rgbx;
extern uint32_t ncols;
extern uint32_t nrows;
extern uint32_t cx;
extern uint32_t cy;
extern uint32_t fg;
// ANSI / VT100 state (programs drive the terminal with escape sequences)
enum class Esc : uint8_t { None, Esc, Csi };
extern Esc esc;
extern char csi[48];
extern unsigned int csi_len;
extern bool ansi_fg_set;
extern bool ansi_bold;
extern bool ansi_reverse;
extern bool wrap_pending;
extern bool cursor_hidden;
extern uint32_t ansi_fg;
extern uint32_t ansi_bg;
extern uint32_t saved_cx;
extern uint32_t saved_cy;
extern uint32_t wall_top;
extern uint32_t wall_bottom;
extern bool ready;
extern utf8::Decoder text_decoder;
extern bool desktop;
extern bool visible;
extern console::Overlay active_overlay;
extern wm::Stack windows;
extern bool composing_terminal;
extern char terminal_title[32];
extern bool desktop_menu;
extern bool panel_menu;
extern unsigned int selection;
extern unsigned int settings_selection;
using wm::Window;
using console::Overlay;
bool modal();
Window window_for(Overlay o);
void sync_focus();
void open_window(Window w);
using Surface=wm::Rect;
extern wm::Placement placements[8];
Surface workspace();
Surface window_box(Window id);
extern Window drag;
extern int grab_x;
extern int grab_y;
extern bool drag_restore;
extern Surface drag_origin;
extern wm::Snap snap_preview;
void cancel_drag();
extern Window resize_window;
extern unsigned int resize_mask;
extern int resize_x;
extern int resize_y;
extern Surface resize_origin;
extern Surface resize_preview;
void cancel_resize();
int minimum_width(Window id);
int minimum_height(Window id);
unsigned files_width();
unsigned files_height();
extern char file_input[64];
extern bool file_editing;
extern bool file_profile_home;
extern bool file_trash_view;
extern bool file_temp_view;
extern bool file_icon_view;
extern console::FileRow file_rows[128];
extern unsigned int file_count;
extern unsigned int file_selected;
extern unsigned int file_offset;
extern char file_path[256];
extern char file_preview[2048];
extern char file_message[96];
extern bool files_home;
extern console::FilesHome home_info;
extern bool pointer_on;
extern bool pointer_drawn;
extern bool input_cz;
extern int mx;
extern int my;
extern int oldx;
extern int oldy;
extern uint8_t buttons;
extern uint32_t saved_pointer[352];
extern uint32_t painted_pointer[352];
extern char net_label[20];
extern char clock_label[16];
extern char date_label[16];
extern bool wireless_detected;
extern bool audio_ready;
extern console::TaskSnapshot task_snapshot;
extern const char * browser_address;
extern const char * browser_body;
extern const char * browser_footer;
extern bool browser_edit;
extern bool more_lines;
extern unsigned int browser_scroll;
extern char settings_layout[32];
extern char settings_wallpaper[32];
extern char settings_edition[32];
extern char settings_version[32];
extern bool personalization;
extern bool wallpaper_edit;
extern char personal_desktop[32];
extern char personal_login[32];
extern char personal_message[96];
extern char personal_path[256];
extern wallpaper_bmp::Image desktop_image;
extern wallpaper_bmp::Image login_image;
extern uint32_t login_top;
extern uint32_t login_bottom;
extern char login_name[32];
extern char auth_message[128];
extern unsigned int password_chars;
extern bool password_field;
extern uint32_t backdrop_scale_x;
extern uint32_t backdrop_scale_y;
extern uint32_t view_x;
extern uint32_t view_y;
extern uint32_t win_x;
extern uint32_t win_y;
extern uint32_t win_w;
extern uint32_t win_h;
extern char status_left[240];
extern char status_right[240];
constexpr uint32_t PANEL_H = wm::TASKBAR_H, TITLE_H = 32, TERM_BG = 0x101722;
extern const char * watermark_lines[2];
extern uint32_t wm_x[2];
extern uint32_t wm_y[2];
extern uint32_t wm_row0;
           // first text row touched by the watermark
inline uint32_t px(uint32_t rgb) {
    if (!rgbx) return rgb;
    return ((rgb & 0xFF) << 16) | (rgb & 0xFF00) | ((rgb >> 16) & 0xFF);
}
inline uint32_t unpx(uint32_t v) { return px(v); }
   // the swap is its own inverse
inline uint32_t mix(uint32_t a, uint32_t b, uint32_t t, uint32_t max) {   // a + (b-a)*t/max per channel
    uint32_t r = 0;
    for (int s = 0; s < 24; s += 8) {
        int ca = (a >> s) & 0xFF, cb = (b >> s) & 0xFF;
        r |= (uint32_t)(ca + (cb - ca) * (int)t / (int)max) << s;
    }
    return r;
}
inline uint32_t bg_at(uint32_t y) {
    if (wall_top == wall_bottom || fb_h < 2) return wall_top;
    return mix(wall_top, wall_bottom, y, fb_h - 1);
}
inline volatile uint32_t* line_ptr(uint32_t y) { return (volatile uint32_t*)(fb + y * fb_pitch); }
void hide_pointer();
void draw_pointer();
void render_cell(uint32_t col, uint32_t row);
void blend_watermark(uint32_t rx, uint32_t ry, uint32_t rw, uint32_t rh);
void draw_cell(uint32_t col, uint32_t row);
void redraw_rows(uint32_t from, uint32_t to);
void scroll();
void newline();
unsigned glyph_count(const char* label);
void layout_watermark();
void text(uint32_t x, uint32_t y, const char* s, uint32_t color, uint32_t bg);
uint32_t desktop_pixel(uint32_t x, uint32_t y, uint32_t base);
unsigned smooth_band(int distance,int radius);
uint32_t aurora_blue(unsigned x,unsigned y);
uint32_t wallpaper_pixel(unsigned x,unsigned y,bool login);
void round_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t radius, uint32_t color, unsigned alpha = 255);
void scaled_text(uint32_t x, uint32_t y, const char* label, uint32_t color, unsigned scale);
void proportional_text(unsigned x,unsigned y,unsigned width,const char* label,uint32_t color,const DisplayGlyph* font,unsigned height);
void display_text(unsigned x,unsigned y,unsigned width,const char* label,uint32_t color);
void body_text(unsigned x,unsigned y,unsigned width,const char* label,uint32_t color);
unsigned body_width(const char* label);
void shadow(uint32_t x, uint32_t y, uint32_t w, uint32_t h);
void terminal_geometry(bool preserve);
void reset_placements();
void layout();
bool files_grid_active();
unsigned files_grid_columns();
unsigned files_page();
void update_file_page();
void paint_status();
// Windows-style caption buttons (minimize, maximize/restore, close). Each is a
// flat 46 px target flush with the right edge of the title bar; the hit test in
// title_button_at() uses the same rectangles that are painted here.
constexpr int CAPTION_W=46;
extern int title_hover;
extern Window title_click_window;
extern uint64_t title_click_ms;
extern int title_click_x;
extern int title_click_y;
extern Window peek_saved[8];
extern unsigned int peek_count;
void title_controls(unsigned x,unsigned y,unsigned w,Window id);
void paint_terminal();
void menu_item(uint32_t x, uint32_t y, uint32_t width, const char* label, unsigned index);
// ---------------------------------------------------------------- taskbar
// One Windows-style bar along the bottom: Start, pinned and running apps,
// then the tray (network, keyboard layout, clock) and a "show desktop" edge.
constexpr int TASKBAR_H=wm::TASKBAR_H, START_W=52, TASK_W=48;
constexpr unsigned MOTION_STEPS=4;
extern unsigned int launcher_phase;
struct TaskApp { const char* label; unsigned icon; int key; Window win; bool pinned; };
extern const TaskApp TASK_APPS[9];
constexpr unsigned TASK_APP_COUNT=sizeof(TASK_APPS)/sizeof(TASK_APPS[0]);
enum TaskHit : int { TaskNone=-1, TaskStart=0, TaskBar=1, TaskItem=100, TaskNet=200, TaskLang, TaskClock, TaskDesktop };
bool task_running(const TaskApp& a);
bool task_focused(const TaskApp& a);
Surface dock_box();
Surface tray_desktop();
Surface tray_clock();
Surface tray_lang();
Surface tray_net();
Surface task_slot(unsigned i);
unsigned task_items(unsigned* out);
int dock_hit(int x, int y);
bool launcher_spacious();
bool launcher_dashboard();
Surface launcher_box();
void app_icon(unsigned x,unsigned y,unsigned id,unsigned size);
extern bool installer_available;
extern const char * shortcut_names[6];
constexpr unsigned shortcut_icons[]={1,0,4,2,5,3};
constexpr int shortcut_keys[]={28,20,2,30,5,11};
extern console::FileRow desktop_items[32];
extern console::FileRow desktop_pending;
extern unsigned int desktop_count;
extern unsigned int desktop_slots[32];
extern int desktop_selected;
extern int desktop_drag;
extern int desktop_press_x;
extern int desktop_press_y;
extern bool desktop_dragging;
extern bool desktop_pending_valid;
extern Surface desktop_menu_box;
void reset_desktop_items();
Surface shortcut_box(unsigned i);
unsigned desktop_capacity();
int desktop_item_at(int x,int y);
void paint_desktop_items();
void paint_desktop_menu();
Window window_at(int x,int y);
int title_button_at(int x,int y);
int exposed_shortcut(int x,int y);
void paint_shortcuts();
void taskbar_backdrop(unsigned x0,unsigned x1);
void taskbar_hover(Surface r,bool on,unsigned alpha=40);
void paint_tray();
void paint_dock();
extern bool switcher;
extern Window switch_list[8];
extern unsigned int switch_count;
extern unsigned int switch_index;
unsigned window_icon(Window w);
const char* window_label(Window w);
void build_switch_list();
void paint_switcher();
extern char assistant_question[160];
extern char assistant_answer[640];
void assistant_text(int x,int y,int width,int lines,const char* input,unsigned color,unsigned bg);
Surface assistant_card(Surface b,unsigned i);
void paint_assistant();
extern console::SecurityResult security_result;
extern char security_path[256];
Surface security_scan_button(Surface b);
void paint_security();
extern console::UpdateView update_view;
void join3(char* out,unsigned cap,const char* a,const char* b="",const char* c="");
Surface updates_button(Surface b,unsigned i);
bool update_button_enabled(unsigned i);
void paint_updates();
void paint_tasks();
constexpr unsigned launcher_order[]={0,4,5,1,6,7,8,9};
constexpr unsigned launcher_icons[]={0,1,4,2,7,5,8,9};
extern const char * launcher_labels[8];
Surface launcher_tile(Surface b,unsigned i);
Surface launcher_action(Surface b,unsigned i);
Surface launcher_quick(Surface b,unsigned i);
constexpr unsigned launcher_quick_order[]={1,9,8};
void paint_launcher_dashboard();
void paint_start();
Surface browser_box();
void paint_browser();
void paint_personalization();
void paint_settings();
// Shared geometry for drawing and hit testing the file manager navigation.
constexpr unsigned PLACE_TOP=144, PLACE_H=26;
unsigned files_sidebar_width();
unsigned files_place_count();
int files_place_key(unsigned i);
bool home_layout();
constexpr unsigned home_order[]={0,1,4,6,5};
constexpr unsigned home_icons[]={1,10,1,5,11,13,12};
Surface home_tile(Surface b,unsigned i);
Surface home_volume(Surface b);
Surface home_security(Surface b);
void paint_files_home();
void paint_files();
void paint_login_dashboard();
void paint_auth();
extern char wizard_app[40];
extern char wizard_title[128];
extern char wizard_value[256];
extern char wizard_action[32];
extern bool wizard_choices;
extern bool wizard_palette;
extern int wizard_layout;
extern int wizard_theme;
extern int hovered_option;
Surface wizard_box();
void paint_wizard();
extern bool startup_welcome;
extern unsigned int startup_frame;
void paint_startup();
void paint_desktop();
extern const uint32_t PALETTE[16];
uint32_t color256(unsigned n);
uint32_t cell_fg();
Cell blank();
uint32_t top_row();
void clamp_cursor();
void erase(uint32_t row, uint32_t from, uint32_t to);
void sgr(const int* p, unsigned n);
void run_csi(char final);

} // namespace desk
