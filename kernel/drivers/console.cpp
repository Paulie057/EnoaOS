// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "console.h"
#include "window_stack.h"
#include "window_geometry.h"
#include "keymap.h"
#include "../lib/string.h"
#include "../lib/print.h"
#include "../../common/utf8.h"
#include "../../common/profile.h"

extern "C" uint64_t enoa_uptime_ms() __attribute__((weak));

namespace {

uint64_t uptime_ms(){return enoa_uptime_ms?enoa_uptime_ms():0;}

const uint8_t FONT[utf8::FONT_GLYPHS][16] = {
#include "font8x16.inc"
};

const uint8_t UI_FONT[utf8::FONT_GLYPHS][128] = {
#include "ui-font.inc"
};

struct DisplayGlyph { uint8_t advance; uint8_t mask[24*26]; };
const DisplayGlyph DISPLAY_FONT[utf8::FONT_GLYPHS] = {
#include "display-font.inc"
};
const DisplayGlyph BODY_FONT[utf8::FONT_GLYPHS] = {
#include "body-font.inc"
};
constexpr uint32_t CW = 8, CH = 16;
constexpr uint32_t MAX_COLS = 240, MAX_ROWS = 100;   // up to 1920x1600

constexpr uint32_t DEFAULT_BG = 0xFFFFFFFF;     // the wallpaper / terminal background shows through
struct Cell { uint32_t c; uint32_t fg; uint32_t bg = DEFAULT_BG; };
Cell grid[MAX_ROWS][MAX_COLS];

uint8_t*  fb;
uint32_t  fb_w, fb_h, fb_pitch;
bool      rgbx;
uint32_t  ncols, nrows;      // whole screen in cells
uint32_t  cx, cy = 1;        // cursor (row 0 = status bar)
uint32_t  fg = color::WHITE;

// ANSI / VT100 state (programs drive the terminal with escape sequences)
enum class Esc : uint8_t { None, Esc, Csi };
Esc       esc = Esc::None;
char      csi[48]; unsigned csi_len;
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
using wm::Window;
using console::Overlay;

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

using Surface=wm::Rect;
wm::Placement placements[wm::CAPACITY];
Surface workspace(){return wm::work_area(int(fb_w),int(fb_h));}
Surface window_box(Window id){
    if(unsigned(id)>=wm::CAPACITY)return {};
    return placements[unsigned(id)].box(workspace());
}
Window drag=Window::None;int grab_x,grab_y;
bool drag_restore=false;   // dragging the title of a maximized or snapped window restores it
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
char file_input[64];bool file_editing,file_profile_home,file_trash_view,file_temp_view,file_icon_view;

console::FileRow file_rows[128];unsigned file_count,file_selected,file_offset;
char file_path[256],file_preview[2048],file_message[96];
bool files_home=false;
console::FilesHome home_info{};
bool pointer_on=false,pointer_drawn=false,input_cz=true;int mx,my,oldx,oldy;uint8_t buttons;
uint32_t saved_pointer[16*22],painted_pointer[16*22];
void hide_pointer();void draw_pointer();void paint_files();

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
uint32_t  view_x, view_y;   // terminal text origin; row 0 is reserved
uint32_t  win_x, win_y, win_w, win_h;
char status_left[240], status_right[240];
constexpr uint32_t PANEL_H = wm::TASKBAR_H, TITLE_H = 32, TERM_BG = 0x101722;

void paint_desktop();
void paint_status();
void paint_terminal();

const char* watermark_lines[2];           // watermark lines
uint32_t  wm_x[2], wm_y[2];  // pixel positions
uint32_t  wm_row0;           // first text row touched by the watermark

inline uint32_t px(uint32_t rgb) {
    if (!rgbx) return rgb;
    return ((rgb & 0xFF) << 16) | (rgb & 0xFF00) | ((rgb >> 16) & 0xFF);
}
inline uint32_t unpx(uint32_t v) { return px(v); }   // the swap is its own inverse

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

void hide_pointer(){if(!pointer_drawn)return;
 for(int y=0;y<22;y++)for(int x=0;x<16;x++){int xx=oldx+x,yy=oldy+y;if(xx>=int(fb_w)||yy>=int(fb_h))continue;auto* p=line_ptr(yy)+xx;unsigned i=y*16+x;if(*p==painted_pointer[i])*p=saved_pointer[i];}pointer_drawn=false;}
void draw_pointer(){if(!pointer_on||!desktop||pointer_drawn||active_overlay==console::Overlay::Startup)return;oldx=mx;oldy=my;
 for(int y=0;y<22;y++)for(int x=0;x<16;x++){int xx=mx+x,yy=my+y;if(xx>=int(fb_w)||yy>=int(fb_h))continue;auto* p=line_ptr(yy)+xx;unsigned i=y*16+x;saved_pointer[i]=*p;if((y<18&&x<=y/2)||(y>=12&&x>=5&&x<=7))*p=px(x==0||x==y/2?0x101827:0xFFFFFF);painted_pointer[i]=*p;}pointer_drawn=true;}
void render_cell(uint32_t col, uint32_t row) {
    if (desktop && !composing_terminal && (!visible || active_overlay != console::Overlay::None)) return;
    const Cell& cell = grid[row][col];
    const uint8_t* g = FONT[utf8::glyph(cell.c)];
    uint32_t pf = px(cell.fg);
    for (uint32_t y = 0; y < CH; y++) {
        uint32_t py = view_y + row * CH + y;
        if (py >= fb_h || view_x + col * CW >= fb_w) break;
        uint32_t pb = px(cell.bg != DEFAULT_BG ? cell.bg : desktop ? TERM_BG : bg_at(py));
        auto* line = line_ptr(py) + view_x + col * CW;
        uint8_t bits = g[y];
        for (uint32_t x = 0; x < CW && view_x + col * CW + x < fb_w; x++) line[x] = (bits & (0x80 >> x)) ? pf : pb;
    }
}

// Blends watermark pixels that fall inside the given pixel rectangle.
void blend_watermark(uint32_t rx, uint32_t ry, uint32_t rw, uint32_t rh) {
    static const uint32_t colors[2] = {0xC8CCD4, 0x8A8F98};
    static const uint32_t alpha[2]  = {150, 110};          // of 255
    for (int l = 0; l < 2; l++) {
        if (!watermark_lines[l]) continue;
        utf8::Decoder decoder;
        unsigned i = 0;
        for (const char* c = watermark_lines[l]; *c; ++c) {
            uint32_t cp;
            if (!decoder.feed((uint8_t)*c, cp)) continue;
            uint32_t gx = wm_x[l] + i++ * CW, gy = wm_y[l];
            if (gx + CW <= rx || gx >= rx + rw || gy + CH <= ry || gy >= ry + rh) continue;
            const uint8_t* g = FONT[utf8::glyph(cp)];
            for (uint32_t y = 0; y < CH; y++) {
                uint32_t py = gy + y;
                if (py < ry || py >= ry + rh || py >= fb_h) continue;
                auto* line = line_ptr(py);
                for (uint32_t x = 0; x < CW; x++) {
                    uint32_t pxx = gx + x;
                    if (!(g[y] & (0x80 >> x)) || pxx < rx || pxx >= rx + rw || pxx >= fb_w) continue;
                    uint32_t under = unpx(line[pxx]);
                    line[pxx] = px(mix(under, colors[l], alpha[l], 255));
                }
            }
        }
    }
}

void draw_cell(uint32_t col, uint32_t row) {
    render_cell(col, row);
    if (!desktop && row >= wm_row0) blend_watermark(col * CW, row * CH, CW, CH);
}

void redraw_rows(uint32_t from, uint32_t to) {   // [from, to)
    for (uint32_t r = from; r < to; r++)
        for (uint32_t c = 0; c < ncols; c++) render_cell(c, r);
    if (!desktop) blend_watermark(0, from * CH, fb_w, (to - from) * CH);
}

void scroll() {
    if (nrows < 2) return;
    memmove(&grid[1][0], &grid[2][0], sizeof(Cell) * MAX_COLS * (nrows - 2));
    for (uint32_t c = 0; c < ncols; c++) grid[nrows - 1][c] = Cell{' ', fg, ansi_bg};
    // Redraw only the terminal viewport: never move desktop or panel pixels.
    redraw_rows(1, nrows);
}

void newline() {
    cx = 0;
    wrap_pending = false;
    if (++cy >= nrows) { scroll(); cy = nrows - 1; }
}

unsigned glyph_count(const char* label) {
    unsigned count = 0;
    utf8::Decoder decoder;
    uint32_t cp;
    while (*label) if (decoder.feed((uint8_t)*label++, cp)) count++;
    return count;
}

void layout_watermark() {
    wm_row0 = nrows;
    uint32_t reserve = desktop ? PANEL_H + 16 : 24;
    uint32_t y = fb_h > reserve + 2 * CH + 4 ? fb_h - reserve - 2 * CH - 4 : 0;
    for (int l = 0; l < 2; l++) {
        if (!watermark_lines[l]) continue;
        uint32_t w = glyph_count(watermark_lines[l]) * CW;
        wm_x[l] = fb_w > w + 24 ? fb_w - w - 24 : 0;
        wm_y[l] = y + l * (CH + 4);
        uint32_t row = wm_y[l] / CH;
        if (row < wm_row0) wm_row0 = row;
    }
}

// All desktop labels use the same built-in bitmap font as the terminal.
void text(uint32_t x, uint32_t y, const char* s, uint32_t color, uint32_t bg) {
    utf8::Decoder decoder;
    for (; *s && x + CW <= fb_w; s++) {
        uint32_t codepoint;
        if (!decoder.feed((uint8_t)*s, codepoint)) continue;
        const uint8_t* glyph = FONT[utf8::glyph(codepoint)];
        for (uint32_t dy = 0; dy < CH && y + dy < fb_h; dy++) {
            auto* line = line_ptr(y + dy) + x;
            for (uint32_t dx = 0; dx < CW; dx++)
                line[dx] = px(desktop ? mix(bg,color,UI_FONT[utf8::glyph(codepoint)][dy*CW+dx],255) : (glyph[dy] & (0x80 >> dx) ? color : bg));
        }
        x += CW;
    }
}


uint32_t desktop_pixel(uint32_t x, uint32_t y, uint32_t base) {
    // Integer-only aurora ribbons: no FPU, external texture or GPU dependency.
    int nx = (int)((uint64_t)x * backdrop_scale_x >> 10);
    int ny = (int)((uint64_t)y * backdrop_scale_y >> 10);
    int dx = nx - 180, dy = ny - 140;
    int glow = 255 - ((dx * dx + dy * dy) >> 9);
    if (glow > 0) base = mix(base, 0x1D3557, glow * 55 / 255, 255);
    int ridge = ny - (580 - nx / 4 - ((nx - 490) * (nx - 490)) / 1400);
    if (ridge > -280 && ridge < 150) {
        int alpha = ridge < 0 ? (280 + ridge) * 145 / 280 : (150 - ridge) * 145 / 150;
        base = mix(base, 0x168DB6, alpha, 255);
        int distance = ridge < 0 ? -ridge : ridge;
        if (distance < 18) base = mix(base, 0x79F0EF, (18 - distance) * 100 / 18, 255);
    }
    int fold = ny - (735 - nx / 2 - nx * nx / 5700);
    if (fold > -8 && fold < 180) {
        int alpha = fold < 12 ? (fold + 8) * 150 / 20 : (180 - fold) * 150 / 168;
        base = mix(base, 0x246AC2, alpha, 255);
    }
    static constexpr int noise[4][4] = {{-2,0,-1,1},{1,-1,2,0},{-1,1,-2,0},{2,0,1,-1}};
    uint32_t rgb = 0;
    for (int shift = 0; shift < 24; shift += 8) {
        int v = int((base >> shift) & 255) + noise[y % 4][x % 4];
        rgb |= uint32_t(v < 0 ? 0 : v > 255 ? 255 : v) << shift;
    }
    return rgb;
}

// Smooth, original layered Aurora ribbons in normalized integer coordinates.
// Used only by the factory blue preset; other presets and user BMPs are untouched.
unsigned smooth_band(int distance,int radius){
    if(distance<0)distance=-distance;
    if(distance>=radius)return 0;
    unsigned t=unsigned((radius-distance)*256/radius);
    return (t*t*(768-2*t))>>16;
}
uint32_t aurora_blue(unsigned x,unsigned y){
    int nx=int(uint64_t(x)*backdrop_scale_x>>10);
    int ny=int(uint64_t(y)*backdrop_scale_y>>10);
    unsigned t=unsigned(ny)*255/768;
    uint32_t base=mix(0x103E78,0x092A52,t,255);
    int center=610-nx*3/5-((nx-440)*(nx-440))/1900;
    int lower=790-nx/3-((nx-730)*(nx-730))/2500;
    base=mix(base,0x087FAD,smooth_band(ny-center,200)*155/256,255);
    base=mix(base,0x12B8CE,smooth_band(ny-center+24,78)*184/256,255);
    base=mix(base,0xA5F9F4,smooth_band(ny-center+29,20)*155/256,255);
    base=mix(base,0x226BC2,smooth_band(ny-lower,170)*170/256,255);
    base=mix(base,0x52C4F1,smooth_band(ny-lower+18,36)*110/256,255);
    return base;
}
uint32_t wallpaper_pixel(unsigned x,unsigned y,bool login){
    const auto& im=login?login_image:desktop_image;
    if(im.pixels){
        // Aspect-cover, centered; use 64-bit arithmetic for the source mapping.
        unsigned sw=im.width,sh=im.height;
        if(uint64_t(sw)*fb_h>uint64_t(sh)*fb_w)sw=unsigned(uint64_t(sh)*fb_w/fb_h);
        else sh=unsigned(uint64_t(sw)*fb_h/fb_w);
        if(!sw)sw=1;if(!sh)sh=1;
        auto rgb=wallpaper_bmp::sample(im,(im.width-sw)/2+uint64_t(x)*sw/fb_w,(im.height-sh)/2+uint64_t(y)*sh/fb_h);
        return login?mix(rgb,0x102840,55,255):rgb;
    }
    if((login?login_top:wall_top)==0x0B3059&&(login?login_bottom:wall_bottom)==0x07192F){
        uint32_t c=aurora_blue(x,y);
        return login?mix(c,0x102840,42,255):c;
    }
    return desktop_pixel(x,y,login?mix(login_top,login_bottom,y,fb_h>1?fb_h-1:1):bg_at(y));
}
void round_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t radius, uint32_t color, unsigned alpha = 255) {
    if (radius > w / 2) radius = w / 2;
    if (radius > h / 2) radius = h / 2;
    for (uint32_t row = 0; row < h; row++) {
        uint32_t inset = 0;
        uint32_t dy = row < radius ? radius - row : row >= h - radius ? row - (h - radius) + 1 : 0;
        if (dy) while (inset < radius && (radius-inset)*(radius-inset)+dy*dy > radius*radius) inset++;
        if (alpha == 255) {
            console::fill_rect(x + inset, y + row, w - inset * 2, 1, color);
        } else if (y + row < fb_h) {
            auto* line = line_ptr(y + row);
            for (unsigned xx = x + inset; xx < x + w - inset && xx < fb_w; ++xx)
                line[xx] = px(mix(unpx(line[xx]), color, alpha, 255));
        }
    }
}

void scaled_text(uint32_t x, uint32_t y, const char* label, uint32_t color, unsigned scale) {
    utf8::Decoder decoder;
    for (; *label; label++) {
        uint32_t cp; if (!decoder.feed((uint8_t)*label, cp)) continue;
        const uint8_t* glyph = UI_FONT[utf8::glyph(cp)];
        for(unsigned dy=0;dy<CH;dy++)for(unsigned dx=0;dx<CW;dx++){
            unsigned alpha=glyph[dy*CW+dx];
            if(!alpha)continue;
            for(unsigned sy=0;sy<scale;sy++)for(unsigned sx=0;sx<scale;sx++){
                unsigned xx=x+dx*scale+sx,yy=y+dy*scale+sy;
                if(xx<fb_w && yy<fb_h){auto* p=line_ptr(yy)+xx;*p=px(mix(unpx(*p),color,alpha,255));}
            }
        }
        x += CW * scale;
    }
}

void proportional_text(unsigned x,unsigned y,unsigned width,const char* label,uint32_t color,const DisplayGlyph* font,unsigned height){
    utf8::Decoder decoder;
    unsigned start=x;
    for(;*label;label++){
        uint32_t cp;if(!decoder.feed(uint8_t(*label),cp))continue;
        const auto& g=font[utf8::glyph(cp)];
        if(x-start+g.advance>width)break;
        for(unsigned dy=0;dy<height&&y+dy<fb_h;dy++)
            for(unsigned dx=0;dx<24&&x+dx<fb_w&&x-start+dx<width;dx++){
                unsigned alpha=g.mask[dy*24+dx];
                if(alpha){auto* p=line_ptr(y+dy)+x+dx;*p=px(mix(unpx(*p),color,alpha,255));}
            }
        x+=g.advance;
    }
}
void display_text(unsigned x,unsigned y,unsigned width,const char* label,uint32_t color){
    proportional_text(x,y,width,label,color,DISPLAY_FONT,26);
}
void body_text(unsigned x,unsigned y,unsigned width,const char* label,uint32_t color){
    proportional_text(x,y,width,label,color,BODY_FONT,19);
}
unsigned body_width(const char* label){
    unsigned width=0;utf8::Decoder decoder;
    for(;*label;label++){uint32_t cp;if(decoder.feed(uint8_t(*label),cp))width+=BODY_FONT[utf8::glyph(cp)].advance;}
    return width;
}
void shadow(uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
    round_rect(x + 7, y + 10, w, h, 14, 0x020610, 45);
    round_rect(x + 3, y + 4, w, h, 12, 0x020610, 90);
}

// Change terminal dimensions without writing beyond the fixed cell backing store.
// Keep the cursor visible and the overlapping cells; no text reflow/scrollback yet.
void terminal_geometry(bool preserve) {
    auto box=window_box(Window::Terminal);
    win_x=box.x;win_y=box.y;win_w=box.w;win_h=box.h;
    view_x=win_x+8;
    view_y=win_y+TITLE_H+8-CH;
    unsigned cols=(win_w-16)/CW,rows=(win_h-TITLE_H-16)/CH+1;
    if(cols>MAX_COLS)cols=MAX_COLS;
    if(rows>MAX_ROWS)rows=MAX_ROWS;
    if(!cols)cols=1;
    if(rows<2)rows=2;
    if(preserve && (cols!=ncols || rows!=nrows)) {
        unsigned shift=cy>=rows?cy-(rows-1):0;
        unsigned keep_rows=nrows-1-shift;
        if(keep_rows>rows-1)keep_rows=rows-1;
        if(shift && keep_rows)memmove(&grid[1][0],&grid[1+shift][0],sizeof(Cell)*MAX_COLS*keep_rows);
        unsigned keep_cols=ncols<cols?ncols:cols;
        for(unsigned y=1;y<MAX_ROWS;y++)for(unsigned x=0;x<MAX_COLS;x++)
            if(y>keep_rows || x>=keep_cols)grid[y][x]=Cell{' ',fg,ansi_bg};
        cy-=shift;
        saved_cy=saved_cy>shift?saved_cy-shift:1;
        if(saved_cy>=rows)saved_cy=rows-1;
        if(saved_cx>=cols)saved_cx=cols-1;
        if(wrap_pending && cols>ncols && cx+1<cols)++cx;
        if(cx>=cols)cx=cols-1;
        wrap_pending=false;
    }
    ncols=cols;nrows=rows;
    layout_watermark();
}
void reset_placements() {
    int w=fb_w,h=fb_h,margin=w>=800?64:16;
    auto area=workspace();
    auto reset=[&](Window id,Surface box){placements[unsigned(id)].reset(box,area);};
    int tw=((w-margin*2-16)/int(CW))*int(CW)+16;
    int th=((h-40-int(PANEL_H)-64-int(TITLE_H)-16)/int(CH))*int(CH)+int(TITLE_H)+16;
    reset(Window::Terminal,{margin,40,tw,th});
    reset(Window::Files,{w>=800?80:16,24,w>=800?w-160:w-32,h>=500?h-int(PANEL_H)-72:h-int(PANEL_H)-32});
    int bw=w>=920?840:w-32;
    reset(Window::Browser,{(w-bw)/2,16,bw,h-16-int(PANEL_H)-12});
    int sw=w>=800?640:w-32,sy=h>=320?32:12;
    int sh=area.h-(sy-area.y);
    if(sh>280)sh=280;
    reset(Window::Settings,{(w-sw)/2,sy,sw,sh});
    int jw=w>=800?640:w-32,jh=area.h>=340?340:area.h;
    reset(Window::Assistant,{(w-jw)/2,area.y+(area.h-jh)/2,jw,jh});
    reset(Window::Security,{(w-jw)/2,area.y+(area.h-jh)/2,jw,jh});
    int mw=w>=900?780:w-32,mh=area.h>=480?480:area.h;
    reset(Window::Tasks,{(w-mw)/2,area.y+(area.h-mh)/2,mw,mh});
    int uw=w>=800?600:w-32,uh=area.h>=360?360:area.h;
    reset(Window::Updates,{(w-uw)/2,area.y+(area.h-uh)/2,uw,uh});
}
void layout() {
    view_x=view_y=0;
    if(desktop){reset_placements();terminal_geometry(false);return;}
    ncols=fb_w/CW;nrows=fb_h/CH;
    if(ncols>MAX_COLS)ncols=MAX_COLS;
    if(nrows>MAX_ROWS)nrows=MAX_ROWS;
    if(!ncols)ncols=1;
    if(nrows<2)nrows=2;
    layout_watermark();
}
unsigned files_sidebar_width();
bool files_grid_active(){return file_icon_view&&files_width()>=600&&files_height()>=242;}
unsigned files_grid_columns(){unsigned w=files_width()-files_sidebar_width();return w>=128?w/128:1;}
unsigned files_page(){
    unsigned page=files_grid_active()?files_grid_columns()*((files_height()-150)/92):(files_height()-150)/28;
    return page?page:1;
}
void update_file_page(){
    unsigned page=files_page();
    file_offset=(file_selected/page)*page;
}

void app_icon(unsigned x,unsigned y,unsigned id,unsigned size);
void paint_status() {
    if (!ready) return;
    if (desktop) return;   // Windows-style shell: everything lives in the taskbar
    console::fill_rect(0, 0, fb_w, CH, 0x2A2F3A);
    text(CW, 0, status_left, 0xFFD866, 0x2A2F3A);
    uint32_t len = (uint32_t)strlen(status_right);
    text(fb_w > len * CW + CW ? fb_w - len * CW - CW : 0, 0,
         status_right, 0xC8CCD4, 0x2A2F3A);
}

// Windows-style caption buttons (minimize, maximize/restore, close). Each is a
// flat 46 px target flush with the right edge of the title bar; the hit test in
// title_button_at() uses the same rectangles that are painted here.
constexpr int CAPTION_W=46;
int title_hover=-1;                              // window*4 + button (0 close, 1 max, 2 min)
Window title_click_window=Window::None;          // double-click detection on title bars
uint64_t title_click_ms;int title_click_x,title_click_y;
Window peek_saved[wm::CAPACITY];unsigned peek_count; // windows hidden by "show desktop"
int title_button_at(int x,int y);
void title_controls(unsigned x,unsigned y,unsigned w,Window id) {
    bool focused=windows.focused()==id && active_overlay!=Overlay::Start;
    const bool light=id!=Window::Terminal;
    const unsigned glyph=light?(focused?0x1D3A52:0x6E8496):(focused?0xDCE8F2:0x8296A8);
    for(int b=0;b<3;b++){
        const int bx=int(x+w)-CAPTION_W*(b+1);
        const bool hot=title_hover==int(id)*4+b;
        unsigned ink=glyph;
        if(hot){
            if(b==0){round_rect(bx+3,y+3,CAPTION_W-6,TITLE_H-6,6,0xC42B1C);ink=0xFFFFFF;}
            else round_rect(bx+3,y+3,CAPTION_W-6,TITLE_H-6,6,light?0x7FA7C8:0x8FB4D6,light?70:60);
        }
        const int gx=bx+(CAPTION_W-10)/2,gy=int(y)+(int(TITLE_H)-10)/2;
        if(b==2) console::fill_rect(gx,gy+5,10,1,ink);
        else if(b==1){
            auto outline=[&](int xx,int yy){
                console::fill_rect(xx,yy,10,1,ink);console::fill_rect(xx,yy+9,10,1,ink);
                console::fill_rect(xx,yy,1,10,ink);console::fill_rect(xx+9,yy,1,10,ink);
            };
            if(placements[unsigned(id)].arranged()){
                console::fill_rect(gx+2,gy-2,9,1,ink);console::fill_rect(gx+10,gy-2,1,9,ink);
                outline(gx-1,gy+1);
            }else outline(gx,gy);
        }else for(int i=0;i<10;i++){
            console::fill_rect(gx+i,gy+i,1,1,ink);
            console::fill_rect(gx+9-i,gy+i,1,1,ink);
        }
    }
}

void paint_terminal() {
    if (!visible) return;
    shadow(win_x, win_y, win_w, win_h);
    round_rect(win_x, win_y, win_w, win_h, 10, 0x35475F);
    round_rect(win_x + 1, win_y + 1, win_w - 2, win_h - 2, 9, TERM_BG);
    unsigned title=windows.focused()==Window::Terminal?0x20324A:0x1B2939;
    console::fill_rect(win_x+1,win_y+1,win_w-2,TITLE_H-1,title);
    text(win_x+12,win_y+8,terminal_title,0xE6EDF7,title);
    title_controls(win_x,win_y,win_w,Window::Terminal);
    composing_terminal=true;
    redraw_rows(1, nrows);
    composing_terminal=false;
}

void menu_item(uint32_t x, uint32_t y, uint32_t width, const char* label, unsigned index) {
    uint32_t bg = selection == index ? 0x294D70 : TERM_BG;
    round_rect(x, y, width, 28, 6, bg);
    text(x + 12, y + 6, label, selection == index ? 0xFFFFFF : 0xB8C9DE, bg);
}

// ---------------------------------------------------------------- taskbar
// One Windows-style bar along the bottom: Start, pinned and running apps,
// then the tray (network, keyboard layout, clock) and a "show desktop" edge.
constexpr int TASKBAR_H=wm::TASKBAR_H, START_W=52, TASK_W=48;
constexpr unsigned MOTION_STEPS=4;
unsigned launcher_phase=MOTION_STEPS;
struct TaskApp { const char* label; unsigned icon; int key; Window win; bool pinned; };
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
constexpr unsigned TASK_APP_COUNT=sizeof(TASK_APPS)/sizeof(TASK_APPS[0]);
enum TaskHit : int { TaskNone=-1, TaskStart=0, TaskBar=1, TaskItem=100, TaskNet=200, TaskLang, TaskClock, TaskDesktop };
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
void app_icon(unsigned x,unsigned y,unsigned id,unsigned size){
    static constexpr uint32_t art[][64*64]={
#include "desktop-icons.inc"
    };
    for(unsigned dy=0;dy<size && y+dy<fb_h;++dy) {
        auto* line=line_ptr(y+dy);
        for(unsigned dx=0;dx<size && x+dx<fb_w;++dx) {
            uint32_t sample=art[id][(dy*64/size)*64+dx*64/size], alpha=sample>>24;
            if(alpha==255) line[x+dx]=px(sample&0xffffff);
            else if(alpha) line[x+dx]=px(mix(unpx(line[x+dx]),sample,alpha,255));
        }
    }
}
bool installer_available=false;
const char* shortcut_names[]={"Soubory","Terminál","Web","Nastavení","Studio","Instalace"};
constexpr unsigned shortcut_icons[]={1,0,4,2,5,3};
constexpr int shortcut_keys[]={28,20,2,30,5,11};
console::FileRow desktop_items[console::DESKTOP_ITEMS_MAX]{},desktop_pending{};
unsigned desktop_count=0;
unsigned desktop_slots[console::DESKTOP_ITEMS_MAX]{};
int desktop_selected=-1,desktop_drag=-1,desktop_press_x,desktop_press_y;
bool desktop_dragging=false;
bool desktop_pending_valid=false;
Surface desktop_menu_box{};
void reset_desktop_items(){
    desktop_count=0;desktop_selected=desktop_drag=-1;desktop_dragging=false;desktop_pending_valid=false;desktop_menu=false;
}
Surface shortcut_box(unsigned i) {
    unsigned rows=(fb_h-24-PANEL_H)/88;
    if(!rows) rows=1;
    return {12+int(i/rows)*92,12+int(i%rows)*88,88,84};
}
unsigned desktop_capacity(){
    unsigned rows=(fb_h-24-PANEL_H)/88;
    if(!rows)rows=1;
    // Leave the memory widget and activation notice clear at larger modes.
    unsigned width=fb_w>=800?fb_w-260:fb_w;
    unsigned columns=width>=100?(width-8)/92:0;
    unsigned slots=rows*columns,base=5u+installer_available;
    return slots>base?slots-base:0;
}
int desktop_item_at(int x,int y){
    for(unsigned i=0;i<desktop_count;i++)
        if(desktop_slots[i]<desktop_capacity()&&shortcut_box(5u+installer_available+desktop_slots[i]).contains(x,y))return int(i);
    return -1;
}
void paint_desktop_items(){
    for(unsigned i=0;i<desktop_count;i++){
        if(desktop_slots[i]>=desktop_capacity())continue;
        auto b=shortcut_box(5u+installer_available+desktop_slots[i]);
        if(int(i)==desktop_selected)round_rect(b.x,b.y,b.w,b.h,8,0x456582,130);
        if(desktop_items[i].dir)app_icon(b.x+18,b.y+2,1,52);
        else{
            round_rect(b.x+25,b.y+4,38,48,5,0xD5E4F0);
            round_rect(b.x+29,b.y+8,30,40,3,0xA9C6DE);
            for(unsigned k=0;k<4;k++)console::fill_rect(b.x+34,b.y+16+k*7,20,2,0x426781);
        }
        // Decode and re-encode complete codepoints; never cut a UTF-8 byte sequence.
        char label[48]{};unsigned len=0,n=0;utf8::Decoder dec;
        const char* p=desktop_items[i].name;
        for(;*p && n<10;p++){
            uint32_t cp;if(!dec.feed(uint8_t(*p),cp))continue;
            if(n==9 && p[1]){label[len++]='.';n++;break;}
            char encoded[5]{};unsigned bytes=utf8::encode(cp,encoded);
            for(unsigned k=0;k<bytes;k++)label[len++]=encoded[k];
            ++n;
        }
        label[len]=0;
        int x=b.x+(b.w-int(n)*8)/2;
        scaled_text(x+1,b.y+61,label,0x162334,1);
        scaled_text(x,b.y+60,label,0xEEF4FF,1);
    }
}
void paint_desktop_menu(){
    if(!desktop_menu)return;
    auto b=desktop_menu_box;
    if(panel_menu){
        shadow(b.x,b.y,b.w,b.h);
        round_rect(b.x,b.y,b.w,b.h,12,0x82B5D9);
        round_rect(b.x+1,b.y+1,b.w-2,b.h-2,11,0xE9F3FB);
        const char* names[]={"Správce úloh","Nastavení"};
        const unsigned icons[]={9,2};
        for(unsigned i=0;i<2;i++){
            int y=b.y+6+i*38;
            unsigned fill=mx>=b.x+4&&mx<b.x+b.w-4&&my>=y&&my<y+36?0xB3D8F5:0xE9F3FB;
            round_rect(b.x+4,y,b.w-8,36,6,fill);
            app_icon(b.x+12,y+5,icons[i],26);
            text(b.x+48,y+10,names[i],0x183A56,fill);
        }
        return;
    }
    shadow(b.x,b.y,b.w,b.h);
    round_rect(b.x,b.y,b.w,b.h,9,0x324760);
    round_rect(b.x+1,b.y+1,b.w-2,b.h-2,8,0x162332);
    const char* names[]={"Otevřít plochu","Nová složka","Obnovit","Koš","Dočasné soubory"};
    for(unsigned i=0;i<5;i++){
        int y=b.y+6+i*30;
        if(mx>=b.x+4 && mx<b.x+b.w-4 && my>=y && my<y+28)
            round_rect(b.x+4,y,b.w-8,28,5,0x294D70);
        scaled_text(b.x+14,y+6,names[i],0xE2ECFA,1);
    }
}
Surface browser_box();
Window window_at(int x,int y) {
    for(unsigned i=windows.count();i>0;i--)
        if(window_box(windows.at(i-1)).contains(x,y)) return windows.at(i-1);
    return Window::None;
}
// Caption button under the pointer: window*4 + 0 close, 1 maximize, 2 minimize.
int title_button_at(int x,int y){
    Window id=window_at(x,y);
    if(id==Window::None)return -1;
    auto b=window_box(id);
    int xx=x-b.x,yy=y-b.y;
    if(yy<1||yy>=int(TITLE_H)||xx<b.w-CAPTION_W*3)return -1;
    return int(id)*4+(b.w-1-xx)/CAPTION_W;
}
int exposed_shortcut(int x,int y) {
    if(modal() || active_overlay==Overlay::Start || window_at(x,y)!=Window::None) return 0;
    for(unsigned i=0;i<5u+installer_available;i++)
        if(shortcut_box(i).contains(x,y)) return shortcut_keys[i];
    return 0;
}
void paint_shortcuts() {
    for(unsigned i=0;i<5u+installer_available;i++) {
        auto b=shortcut_box(i);
        app_icon(b.x+18,b.y+2,shortcut_icons[i],52);
        unsigned chars=glyph_count(shortcut_names[i]);
        int x=b.x+(b.w-int(chars)*8)/2;
        scaled_text(x+1,b.y+61,shortcut_names[i],0x162334,1);
        scaled_text(x,b.y+60,shortcut_names[i],0xEEF4FF,1);
    }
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
void taskbar_hover(Surface r,bool on,unsigned alpha=40){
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
// Alt+Tab: windows in most-recently-used order (visible top-down, then minimized).
bool switcher=false;
Window switch_list[wm::CAPACITY];unsigned switch_count,switch_index;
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
char assistant_question[160]{},assistant_answer[640]{};
void assistant_text(int x,int y,int width,int lines,const char* input,unsigned color,unsigned bg){
    if(width<8||lines<1)return;
    unsigned cap=unsigned(width/8);
    if(cap>120)cap=120;
    utf8::Decoder dec;char line[481]{};unsigned len=0,n=0;int row=0;
    for(const char* p=input;*p&&row<lines;p++){
        uint32_t cp;if(!dec.feed(uint8_t(*p),cp))continue;
        if(cp=='\n'||n==cap){
            line[len]=0;text(x,y+row*18,line,color,bg);++row;len=n=0;
            if(row>=lines)break;
            if(cp=='\n')continue;
        }
        if(cp<32||cp==127)cp=' ';
        char bytes[4];unsigned m=utf8::encode(cp,bytes);
        for(unsigned i=0;i<m;i++)line[len++]=bytes[i];++n;
    }
    if(row<lines){line[len]=0;text(x,y+row*18,line,color,bg);}
}
Surface assistant_card(Surface b,unsigned i){
    int cell=(b.w-32)/3;
    return {b.x+16+int(i)*cell,b.y+b.h-42,cell-4,28};
}
void paint_assistant(){
    auto b=window_box(Window::Assistant);
    constexpr unsigned bg=0xE9F3FB,field=0xF9FCFF;
    shadow(b.x,b.y,b.w,b.h);
    round_rect(b.x,b.y,b.w,b.h,12,bg);
    console::fill_rect(b.x,b.y,b.w,32,0xBFD9EE);
    text(b.x+12,b.y+8,"EnoaK",0x235C76,0xBFD9EE);
    title_controls(b.x,b.y,b.w,Window::Assistant);
    scaled_text(b.x+16,b.y+40,"Offline | Asistent EnoaOS",0x235C76,1);
    round_rect(b.x+16,b.y+62,b.w-32,30,7,0x9BBFD9);
    round_rect(b.x+17,b.y+63,b.w-34,28,6,field);
    const char* q=assistant_question[0]?assistant_question:"Napiš dotaz a stiskni Enter";
    // Show the tail of a long input, never start on a UTF-8 continuation byte.
    unsigned len=strlen(q),cap=unsigned(b.w-52)/8;
    if(len>cap){q+=len-cap;while((uint8_t(*q)&0xc0)==0x80)++q;}
    assistant_text(b.x+24,b.y+69,b.w-48,1,q,0x183A56,field);
    int h=b.h-148;
    if(h>0)assistant_text(b.x+16,b.y+104,b.w-32,h/18,assistant_answer,0x24465F,bg);
    const char* labels[]={"Verze","Paměť","Projekt"};
    for(unsigned i=0;i<3;i++){auto r=assistant_card(b,i);round_rect(r.x,r.y,r.w,r.h,6,0xC9DFF0);text(r.x+8,r.y+6,labels[i],0x234760,0xC9DFF0);}
}
console::SecurityResult security_result=console::SecurityResult::NotScanned;
char security_path[256]{};
Surface security_scan_button(Surface b){return {b.x+b.w-112,b.y+b.h-40,96,28};}

void paint_security(){
    const auto b=window_box(Window::Security);
    constexpr unsigned bg=0xE9F3FB,header=0xBFD9EE,card=0xD8E9F5,muted=0x4C6881;
    shadow(b.x,b.y,b.w,b.h);round_rect(b.x,b.y,b.w,b.h,12,bg);
    console::fill_rect(b.x,b.y,b.w,32,header);
    text(b.x+12,b.y+8,"Enoa Security",0x183A56,header);
    title_controls(b.x,b.y,b.w,Window::Security);
    const char* verdict="Zatím neproběhla kontrola";
    unsigned tint=muted;
    switch(security_result){
    case console::SecurityResult::TestMatch: verdict="Nalezena testovací signatura";tint=0x985520;break;
    case console::SecurityResult::NoKnownMatch: verdict="Bez známé shody (ne záruka)";break;
    case console::SecurityResult::Error: verdict="Kontrola nebyla dokončena";tint=0x985520;break;
    case console::SecurityResult::Scanning: verdict="Probíhá ruční kontrola...";tint=0x176E65;break;
    default:break;
    }
    const bool roomy=b.h>=320&&b.w>=500;
    if(roomy){
        scaled_text(b.x+20,b.y+48,"Přehled ochrany",0x183A56,2);
        round_rect(b.x+16,b.y+92,b.w-32,54,8,card);
        text(b.x+28,b.y+101,"OCHRANA V REÁLNÉM ČASE",muted,card);
        text(b.x+28,b.y+123,"Neaktivní - vývojová verze",0x985520,card);
        unsigned cw=(b.w-40)/2;
        round_rect(b.x+16,b.y+154,cw,54,8,card);
        round_rect(b.x+24+cw,b.y+154,cw,54,8,card);
        text(b.x+28,b.y+163,"Signatury",muted,card);
        text(b.x+28,b.y+185,"1 testovací SHA-512",0x24465F,card);
        text(b.x+36+cw,b.y+163,"Karanténa",muted,card);
        text(b.x+36+cw,b.y+185,"Není dostupná",0x985520,card);
        text(b.x+20,b.y+222,"Ruční kontrola souboru:",muted,bg);
        text(b.x+20,b.y+244,verdict,tint,bg);
    }else{
        text(b.x+16,b.y+44,"Ruční kontrola | vývojová verze",muted,bg);
        text(b.x+16,b.y+64,"Ochrana v reálném čase: neaktivní",0x985520,bg);
        text(b.x+16,b.y+84,"Signatury: 1 testovací SHA-512",0x24465F,bg);
        text(b.x+16,b.y+104,"Karanténa: není dostupná",0x985520,bg);
        text(b.x+16,b.y+124,verdict,tint,bg);
    }
    auto button=security_scan_button(b);
    int input_w=b.w-140;
    round_rect(b.x+16,button.y,input_w,28,5,0xF9FCFF);
    const char* p=security_path[0]?security_path:"Cesta k souboru";
    unsigned len=strlen(p),cap=unsigned(input_w-16)/8;
    if(len>cap){p+=len-cap;while((uint8_t(*p)&0xc0)==0x80)++p;}
    assistant_text(b.x+24,button.y+6,input_w-16,1,p,0x183A56,0xF9FCFF);
    unsigned fill=security_result==console::SecurityResult::Scanning?0xD5E2EB:0x176B9B;
    round_rect(button.x,button.y,button.w,button.h,5,fill);
    text(button.x+12,button.y+6,"Prověřit",security_result==console::SecurityResult::Scanning?0x4C6881:0xFFFFFF,fill);
}
console::UpdateView update_view{};
// joins up to three strings (console.cpp is also built into host tests without the kernel printf)
void join3(char* out,unsigned cap,const char* a,const char* b="",const char* c=""){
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
void paint_tasks(){
    auto b=window_box(Window::Tasks);
    constexpr unsigned bg=0xE9F3FB,header=0xBFD9EE,card=0xF9FCFF,ink=0x183A56,muted=0x4C6881;
    shadow(b.x,b.y,b.w,b.h);round_rect(b.x,b.y,b.w,b.h,12,bg);
    console::fill_rect(b.x,b.y,b.w,32,header);
    app_icon(b.x+10,b.y+4,9,24);text(b.x+42,b.y+8,"Správce úloh",ink,header);
    title_controls(b.x,b.y,b.w,Window::Tasks);
    bool wide=b.w>=560&&b.h>=260;
    int cw=(b.w-40)/2;
    for(int i=0;i<2;i++){
        int x=b.x+16+i*(cw+8);
        round_rect(x,b.y+44,cw,wide?68:48,8,card);
        text(x+10,b.y+51,i?"RAM":"CPU",muted,card);
        const char* value=i?task_snapshot.memory:task_snapshot.cpu;
        assistant_text(x+10,b.y+69,cw-20,1,value[0]?value:"--",ink,card);
        if(wide){
            unsigned pct=i?(task_snapshot.ram_total?unsigned(task_snapshot.ram_used*100/task_snapshot.ram_total):0):task_snapshot.cpu_percent;
            if(pct>100)pct=100;
            round_rect(x+10,b.y+96,cw-20,6,3,0xD5E6F3);
            if(pct)round_rect(x+10,b.y+96,(cw-20)*pct/100,6,3,i?0x4CA49B:0x428BD0);
        }
    }
    int top=b.y+(wide?124:102);
    text(b.x+16,top,"Vlákna systému",ink,bg);
    top+=20;
    round_rect(b.x+12,top,b.w-24,24,5,header);
    text(b.x+20,top+4,"TID",muted,header);
    text(b.x+76,top+4,"Název",muted,header);
    if(wide){text(b.x+b.w-304,top+4,"Stav",muted,header);text(b.x+b.w-192,top+4,"Typ",muted,header);text(b.x+b.w-104,top+4,"CPU ms",muted,header);}
    else text(b.x+b.w-104,top+4,"Stav",muted,header);
    top+=28;
    unsigned count=task_snapshot.count;
    for(unsigned i=0;i<count&&top+22<b.y+b.h-24;i++,top+=24){
        auto& row=task_snapshot.rows[i];unsigned fill=i%2?bg:card;
        round_rect(b.x+12,top,b.w-24,22,4,fill);
        assistant_text(b.x+20,top+3,48,1,row.id,ink,fill);
        assistant_text(b.x+76,top+3,wide?b.w-388:b.w-188,1,row.name,ink,fill);
        assistant_text(b.x+b.w-(wide?304:104),top+3,88,1,row.state,muted,fill);
        if(wide){text(b.x+b.w-192,top+3,row.kernel?"Jádro":"User",muted,fill);assistant_text(b.x+b.w-104,top+3,88,1,row.cpu_ms,ink,fill);}
    }
    text(b.x+16,b.y+b.h-22,"Živý přehled | Esc",muted,bg);
}
constexpr unsigned launcher_order[]={0,4,5,1,6,7,8,9};
constexpr unsigned launcher_icons[]={0,1,4,2,7,5,8,9};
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
constexpr unsigned launcher_quick_order[]={1,9,8};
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
void paint_personalization(){
    auto b=window_box(Window::Settings);
    constexpr unsigned bg=0xE9F3FB,header=0xBFD9EE,ink=0x183A56,muted=0x4C6881;
    shadow(b.x,b.y,b.w,b.h);round_rect(b.x,b.y,b.w,b.h,12,bg);
    console::fill_rect(b.x,b.y,b.w,32,header);
    text(b.x+16,b.y+8,"Personalizace",ink,header);title_controls(b.x,b.y,b.w,Window::Settings);
    if(wallpaper_edit){
        text(b.x+16,b.y+42,"Cesta k obrázku BMP",ink,bg);
        round_rect(b.x+12,b.y+70,b.w-24,34,7,0xF9FCFF);
        const char* p=personal_path;unsigned n=strlen(p),cap=(b.w-48)/8;
        if(n>cap){p+=n-cap;while((uint8_t(*p)&0xc0)==0x80)++p;}
        assistant_text(b.x+24,b.y+79,b.w-48,1,p,ink,0xF9FCFF);
        assistant_text(b.x+16,b.y+116,b.w-32,2,"24bit BMP | max. 1920 × 1080 | Enter uložit",muted,bg);
    }else{
        const char* labels[]={"Plocha: další motiv","Přihlášení: další motiv","Plocha: vlastní BMP","Přihlášení: vlastní BMP"};
        for(unsigned i=0;i<4;i++){
            int y=b.y+36+i*30;unsigned fill=selection==i?0xB3D8F5:0xF9FCFF;
            round_rect(b.x+12,y,b.w-24,27,6,fill);
            text(b.x+22,y+5,labels[i],ink,fill);
            if(i<2&&b.w>=520)assistant_text(b.x+b.w-168,y+5,148,1,i?personal_login:personal_desktop,0x175B91,fill);
        }
    }
    assistant_text(b.x+16,b.y+b.h-23,b.w-32,1,personal_message[0]?personal_message:"Esc zpět | šipky a Enter",muted,bg);
}
void paint_settings() {
    if(personalization){paint_personalization();return;}
    auto box=window_box(Window::Settings);
    uint32_t x=box.x,y=box.y,w=box.w,h=box.h;
    constexpr unsigned APP_BG=0xE9F3FB;
    bool compact=h<232;
    unsigned first=compact?62:72,second=compact?112:136;
    shadow(x, y, w, h);
    round_rect(x, y, w, h, 12, 0xBFD9EE);
    text(x + 16, y + 8, "Nastavení EnoaOS", 0x183A56, 0xBFD9EE);
    title_controls(x,y,w,Window::Settings);
    console::fill_rect(x + 1, y + TITLE_H, w - 2, h - TITLE_H - 1, APP_BG);
    if(w>=500&&settings_version[0]){
        text(x+16,y+44,"EnoaOS",0x4C6881,APP_BG);
        text(x+80,y+44,settings_version,0x183A56,APP_BG);
        text(x+320,y+44,"Edice:",0x4C6881,APP_BG);
        text(x+384,y+44,settings_edition,0x183A56,APP_BG);
    }else{
        text(x + 16, y + 44, "Systém: EnoaOS | Edice:", 0x4C6881, APP_BG);
        text(x + 200, y + 44, settings_edition, 0x183A56, APP_BG);
    }
    round_rect(x+12,y+first,w-24,28,7,selection==0?0xB3D8F5:0xF9FCFF);
    text(x+24,y+first+6,"Klávesnice: přepnout CZ / US",0x234760,selection==0?0xB3D8F5:0xF9FCFF);
    text(x+28,y+first+30,settings_layout,0x175B91,APP_BG);
    round_rect(x+12,y+second,w-24,28,7,selection==1?0xB3D8F5:0xF9FCFF);
    text(x+24,y+second+6,"Personalizace: tapety",0x234760,selection==1?0xB3D8F5:0xF9FCFF);
    text(x+28,y+second+30,settings_wallpaper,0x175B91,APP_BG);
    unsigned third=compact?162:200;
    if(third+28<h){
        round_rect(x+12,y+third,w-24,28,7,selection==2?0xB3D8F5:0xF9FCFF);
        text(x+24,y+third+6,"Aktualizace systému",0x234760,selection==2?0xB3D8F5:0xF9FCFF);
    }
    if(third+56<h)text(x+16,y+third+40,"Šipky / Enter | Esc zpět",0x4C6881,APP_BG);
}

// Shared geometry for drawing and hit testing the file manager navigation.
constexpr unsigned PLACE_TOP=144, PLACE_H=26;
unsigned files_sidebar_width() {
    return files_width()>=640 && files_height()>=220 && !file_editing && !file_preview[0] ? 152 : 0;
}
unsigned files_place_count() {
    if(!files_sidebar_width()) return 0;
    unsigned room=(files_height()-32-PLACE_TOP)/PLACE_H;
    unsigned total=2+profile::QUICK_COUNT;
    total+=4;
    return room<total?room:total;
}
int files_place_key(unsigned i) {
    if(i==2+profile::QUICK_COUNT)return console::DesktopTrash;
    if(i==3+profile::QUICK_COUNT)return console::DesktopTemp;
    if(i==4+profile::QUICK_COUNT)return console::DesktopPrograms;
    if(i==5+profile::QUICK_COUNT)return console::DesktopProgramData;
    return i==0?23:i==1?24:int(profile::FOLDERS[i-2].key);
}
bool home_layout(){return files_home&&files_width()>=780&&files_height()>=420;}
constexpr unsigned home_order[]={0,1,4,6,5};
constexpr unsigned home_icons[]={1,10,1,5,11,13,12};
Surface home_tile(Surface b,unsigned i){
    int side=192,step=(b.w-side-40)/5;
    return {b.x+side+16+int(i)*step,b.y+192,step-8,78};
}
Surface home_volume(Surface b){return {b.x+208,b.y+302,b.w-224,64};}
Surface home_security(Surface b){return {b.x+208,b.y+376,b.w-224,32};}
void paint_files_home(){
    auto b=window_box(Window::Files);
    constexpr unsigned bg=0xE0F2FE,bar=0xC8DFEF,ink=0x0F172A,muted=0x415B71,card=0xF9FCFF;
    shadow(b.x,b.y,b.w,b.h);round_rect(b.x,b.y,b.w,b.h,16,bg);
    round_rect(b.x,b.y,b.w,42,16,bar);
    console::fill_rect(b.x,b.y+24,b.w,18,bar);
    app_icon(b.x+12,b.y+4,1,24);body_text(b.x+44,b.y+7,b.w-160,"Soubory",ink);
    title_controls(b.x,b.y,b.w,Window::Files);
    round_rect(b.x+12,b.y+42,b.w-24,36,9,card);
    body_text(b.x+24,b.y+50,b.w-48,"Domů / Tento počítač",ink);
    round_rect(b.x+8,b.y+88,184,b.h-100,10,0xD5E7F5);
    round_rect(b.x+16,b.y+98,168,32,7,0xB3D8F5);
    body_text(b.x+28,b.y+105,148,"Domů",ink);
    body_text(b.x+24,b.y+141,156,"Rychlý přístup",muted);
    for(unsigned i=0;i<profile::QUICK_COUNT;i++){
        unsigned y=b.y+166+i*28;
        app_icon(b.x+24,y+2,home_icons[i],20);
        body_text(b.x+54,y+3,130,profile::FOLDERS[i].label,ink);
    }
    round_rect(b.x+16,b.y+366,168,34,7,0xC6DFF0);
    body_text(b.x+24,b.y+373,156,"Všechny soubory",ink);
    int x=b.x+208,w=b.w-224;
    round_rect(x,b.y+88,w,76,10,0xCDE5F4);
    app_icon(x+12,b.y+103,3,44);
    display_text(x+68,b.y+102,w-84,"Vítejte v EnoaOS",0x102D43);
    body_text(x+68,b.y+136,w-84,"Vaše soubory a projekty na jednom místě.",muted);
    body_text(x,b.y+172,w,"Rychlý přístup",ink);
    for(unsigned i=0;i<5;i++){
        auto t=home_tile(b,i);unsigned id=home_order[i];
        bool exists=home_info.folders&(1u<<id);
        round_rect(t.x,t.y,t.w,t.h,9,exists?card:0xDAE6EE);
        app_icon(t.x+(t.w-38)/2,t.y+6,home_icons[id],38);
        const char* label=profile::FOLDERS[id].label;
        unsigned label_width=body_width(label);
        int inset=label_width<unsigned(t.w-12)?(t.w-label_width)/2:6;
        body_text(t.x+inset,t.y+48,t.w-inset-6,label,exists?ink:muted);
    }
    body_text(x,b.y+280,w,"Systémová jednotka",ink);
    auto v=home_volume(b);round_rect(v.x,v.y,v.w,v.h,9,card);
    app_icon(v.x+12,v.y+9,14,46);
    body_text(v.x+70,v.y+6,v.w-82,"EnoaOS /",ink);
    body_text(v.x+70,v.y+25,v.w-82,home_info.capacity,muted);
    if(home_info.total){
        uint64_t free=home_info.free>home_info.total?home_info.total:home_info.free;
        unsigned pct=unsigned((home_info.total-free)/(home_info.total/100+1));if(pct>100)pct=100;
        round_rect(v.x+70,v.y+48,v.w-82,6,3,0xD4E5F0);
        if(pct)round_rect(v.x+70,v.y+48,(v.w-82)*pct/100,6,3,0x3989CA);
    }
    auto sec=home_security(b);round_rect(sec.x,sec.y,sec.w,sec.h,8,0xC9E9E8);
    app_icon(sec.x+8,sec.y+4,8,24);
    body_text(sec.x+40,sec.y+7,sec.w-52,"Enoa Security | Ruční kontrola",0x235C60);
}
void paint_files(){
 if(home_layout()){paint_files_home();return;}
 auto box=window_box(Window::Files);unsigned x=box.x,y=box.y,w=box.w,h=box.h;
 unsigned side=files_sidebar_width();
 constexpr unsigned APP_BG=0xE9F3FB;
 shadow(x,y,w,h);round_rect(x,y,w,h,12,APP_BG);
 unsigned title=windows.focused()==Window::Files?0xBFD9EE:0xD4E5F3;
 console::fill_rect(x,y,w,32,title);app_icon(x+12,y+4,1,24);text(x+44,y+8,"Enoa Soubory",0x183A56,title);
 title_controls(x,y,w,Window::Files);
 text(x+16,y+46,"< Nahoru",0x175B91,APP_BG);text(x+120,y+46,"Obnovit",0x175B91,APP_BG);
 if(file_trash_view||file_temp_view){
    if(file_trash_view)text(x+224,y+46,"Obnovit",0x175B91,APP_BG);
    text(x+(file_trash_view?304:224),y+46,"Smazat",0x9E3D43,APP_BG);
    if(w>=600)text(x+400,y+46,file_trash_view?"Vysypat koš":"Vyčistit",0x9E3D43,APP_BG);
 }else if(w>=600){
    text(x+224,y+46,"+ Složka",0x175B91,APP_BG);text(x+328,y+46,"Kopírovat",0x175B91,APP_BG);text(x+440,y+46,"Vložit",0x175B91,APP_BG);
    text(x+520,y+46,"Do koše",0x9E3D43,APP_BG);
 }else text(x+224,y+46,"Do koše",0x9E3D43,APP_BG);
 round_rect(x+12,y+72,w-24,28,7,0xF9FCFF);
 char path[256];unsigned limit=(w-((!file_editing&&!file_preview[0]&&w>=600&&h>=242)?96:48))/8;if(limit>255)limit=255;unsigned k=0;for(;file_path[k]&&k<limit;k++)path[k]=file_path[k];path[k]=0;text(x+24,y+78,path,0x183A56,0xF9FCFF);
 if(side){
    round_rect(x+8,y+108,side-16,h-138,7,0xD7E8F7);
    scaled_text(x+20,y+116,"RYCHLÝ PŘÍSTUP",0x4C6881,1);
    for(unsigned i=0;i<files_place_count();i++){
        unsigned yy=y+PLACE_TOP+i*PLACE_H;
        const char* label=i==0?"Domov":i==1?"Počítač":i==2+profile::QUICK_COUNT?"Koš":i==3+profile::QUICK_COUNT?"Dočasné":i==4+profile::QUICK_COUNT?"Programy":i==5+profile::QUICK_COUNT?"ProgramData":profile::FOLDERS[i-2].label;
        round_rect(x+18,yy+5,13,13,3,i==3||i==4?0xD6A75F:0x4689BF);
        if(i==1)console::fill_rect(x+21,yy+8,7,5,0xD7E8F7);
        scaled_text(x+39,yy+5,label,0x25445E,1);
    }
    console::fill_rect(x+side,y+110,1,h-150,0xB8D3E8);
 }
 unsigned page=files_page();
 if(!file_editing&&!file_preview[0]&&w>=600&&h>=242)text(x+w-56,y+80,files_grid_active()?"Seznam":"Ikony",0x175B91,0xF9FCFF);
 if(file_editing){text(x+24,y+116,"Nazev slozky / Enter ulozit / Esc zrusit",0x4C6881,APP_BG);round_rect(x+20,y+148,w-40,36,6,0xFFFFFF);text(x+32,y+158,file_input,0x183A56,0xFFFFFF);}
 else if(file_preview[0]){
    unsigned row=0,col=0,columns=(w-48)/CW,lines=(h-148)/18;
    utf8::Decoder decoder;
    for(const char* p=file_preview;*p&&row<lines;p++){
        uint32_t cp;
        if(!decoder.feed(uint8_t(*p),cp))continue;
        if(cp=='\r')continue;
        if(cp=='\n'){row++;col=0;continue;}
        if(col>=columns){row++;col=0;}
        if(row>=lines)break;
        char encoded[5]{};utf8::encode(cp,encoded);
        text(x+24+col*CW,y+112+row*18,encoded,0x24465F,APP_BG);
        col++;
    }
 }
 else if(files_grid_active()){
    unsigned columns=files_grid_columns(),cell=(w-side)/columns;
    for(unsigned i=0;i<page&&file_offset+i<file_count;i++){
        unsigned n=file_offset+i,xx=x+side+(i%columns)*cell,yy=y+108+(i/columns)*92;
        round_rect(xx+4,yy+3,cell-8,86,8,n==file_selected?0xB3D8F5:0xF5FAFF);
        if(file_rows[n].dir&&!file_trash_view)app_icon(xx+(cell-48)/2,yy+8,1,48);
        else{
            unsigned fx=xx+(cell-32)/2;
            round_rect(fx,yy+8,32,44,4,0xC8DDEC);
            for(unsigned k=0;k<4;k++)console::fill_rect(fx+7,yy+18+k*7,18,2,0x53758E);
        }
        const char* label=file_rows[n].name;
        if(file_profile_home&&file_rows[n].dir)
            for(const auto& folder:profile::FOLDERS)if(!strcmp(label,folder.name)){label=folder.label;break;}
        char clipped[64]{};unsigned len=0,nchars=0,cap=(cell-16)/8;utf8::Decoder dec;
        for(const char* p=label;*p&&nchars<cap;p++){
            uint32_t cp;if(!dec.feed(uint8_t(*p),cp))continue;
            if(nchars+1==cap&&p[1]){clipped[len++]='.';++nchars;break;}
            char enc[5]{};unsigned bytes=utf8::encode(cp,enc);
            if(len+bytes>=sizeof(clipped))break;
            for(unsigned j=0;j<bytes;j++)clipped[len++]=enc[j];++nchars;
        }
        scaled_text(xx+(cell-nchars*8)/2,yy+62,clipped,0x183A56,1);
    }
 }
 else for(unsigned i=0;i<page&&file_offset+i<file_count;i++){
 unsigned n=file_offset+i,yy=y+108+i*28;uint32_t bg=n==file_selected?0xB3D8F5:APP_BG;
 round_rect(x+side+12,yy,w-side-24,27,5,bg);
 if(file_rows[n].dir&&!file_trash_view){round_rect(x+side+24,yy+5,10,7,2,0xD39B42);round_rect(x+side+24,yy+9,22,14,3,0xF1BC62);console::fill_rect(x+side+27,yy+12,16,1,0xFFE0A0);}
 else {round_rect(x+side+27,yy+3,15,21,2,0x175B91);for(unsigned line=0;line<3;line++)console::fill_rect(x+side+30,yy+8+line*4,9,1,0x375783);}
 const char* label=file_rows[n].name;
 if(file_profile_home && file_rows[n].dir)
    for(const auto& folder:profile::FOLDERS)if(!strcmp(label,folder.name)){label=folder.label;break;}
 char name[128]{};unsigned cap=(w-side-96)/8,used=0,glyphs=0;
 utf8::Decoder dec;
 for(const char* p=label;*p && glyphs<cap;p++){
    uint32_t cp;if(!dec.feed(uint8_t(*p),cp))continue;
    char encoded[5]{};unsigned bytes=utf8::encode(cp,encoded);
    if(used+bytes>=sizeof(name))break;
    for(unsigned i=0;i<bytes;i++)name[used++]=encoded[i];
    ++glyphs;
 }
 name[used]=0;text(x+side+56,yy+6,name,0x183A56,bg);
 }
 char status[96];unsigned cap=(w-32)/8;if(cap>95)cap=95;unsigned n=0;for(;file_message[n]&&n<cap;n++)status[n]=file_message[n];status[n]=0;
 text(x+16,y+h-24,status,0x4C6881,APP_BG);
}

void paint_login_dashboard(){
    unsigned w=fb_w*41/100,h=fb_h*74/100,x=(fb_w-w)/2,y=(fb_h-h)/2;
    unsigned center=fb_w/2;
    shadow(x,y,w,h);
    round_rect(x,y,w,h,34,0xC8F6FF,190);
    round_rect(x+1,y+1,w-2,h-2,33,0x306C9F,166);
    auto label=[&](unsigned yy,const char* text,uint32_t color){
        unsigned tw=body_width(text);
        unsigned left=tw<w-32?center-tw/2:x+16;
        body_text(left,yy,w-32-(left-x-16),text,color);
    };
    app_icon(center-105,y+28,3,48);
    display_text(center-46,y+38,160,"EnoaOS",0xFFFFFF);
    display_text(center-64,y+94,200,"Vítej zpět",0xFFFFFF);
    label(y+123,"Přihlášení do EnoaOS",0xDCEFFF);
    int ay=y+214,r=48;
    for(int dy=-r;dy<=r;dy++)for(int dx=-r;dx<=r;dx++){
        int d=dx*dx+dy*dy;
        if(d>r*r)continue;
        unsigned c=d>(r-2)*(r-2)?0xD5F6FF:mix(0x398DDD,0x18477E,unsigned(dy+r),2*r);
        console::fill_rect(center+dx,ay+dy,1,1,c);
    }
    for(int dy=-12;dy<=12;dy++)for(int dx=-12;dx<=12;dx++)
        if(dx*dx+dy*dy<=144)console::fill_rect(center+dx,ay-12+dy,1,1,0xE8F7FF);
    round_rect(center-24,ay+7,48,25,12,0xE8F7FF);
    label(y+278,login_name[0]?login_name:"Uživatelský účet",0xF2FAFF);
    unsigned fx=x+48,fw=w-96,fy=y+320;
    round_rect(fx,fy,fw,46,13,0xC0E9FF,210);
    round_rect(fx+1,fy+1,fw-2,44,12,0x214D79,175);
    if(password_field){
        char mask[30];unsigned n=password_chars<28?password_chars:28;
        for(unsigned i=0;i<n;i++)mask[i]='*';mask[n]=0;
        body_text(fx+18,fy+13,fw-36,n?mask:"Heslo",0xF0FAFF);
    }else body_text(fx+18,fy+13,fw-36,login_name[0]?login_name:"Uživatelské jméno",0xF0FAFF);
    round_rect(fx,fy+62,fw,48,13,0x9CEAFF,210);
    round_rect(fx+1,fy+63,fw-2,46,12,0x087BD0,235);
    label(fy+76,password_field?"Enter: Přihlásit":"Enter: Pokračovat",0xFFFFFF);
    label(fy+125,auth_message,0xE4F5FF);
    label(y+h-37,input_cz?"CZ QWERTZ | Ctrl+Alt+U: US":"US QWERTY | Ctrl+Alt+C: CZ",0xD2EAFF);
}
void paint_auth() {
    if(active_overlay==console::Overlay::Login&&fb_w>=1000&&fb_h>=700){paint_login_dashboard();return;}
    uint32_t center = fb_w / 2;
    bool large = fb_w >= 800 && fb_h >= 600;
    uint32_t w = large ? 480 : fb_w - 32;
    uint32_t h = large ? 380 : 252;
    uint32_t x = center - w / 2, y = fb_h > h ? (fb_h - h) / 2 : 0;
    shadow(x, y, w, h);
    round_rect(x, y, w, h, 24, 0x90CDEA,170);
    round_rect(x + 1, y + 1, w - 2, h - 2, 23, 0x163D61,218);
    auto centered = [&](uint32_t yy, const char* label, uint32_t color, unsigned scale) {
        uint32_t length = 0; utf8::Decoder decoder;
        for (const char* p = label; *p; p++) { uint32_t cp; if (decoder.feed((uint8_t)*p, cp)) length++; }
        // Keep long translated messages within the card at all supported sizes.
        if (length * CW * scale > w - 32) scale = 1;
        uint32_t left = length * CW * scale < w - 24 ? center - length * CW * scale / 2 : x + 12;
        scaled_text(left, yy, label, color, scale);
    };
    if (active_overlay == console::Overlay::Update) {
        centered(y + (large ? 72 : 30), "EnoaOS", 0xFFFFFF, large ? 3 : 2);
        centered(y + (large ? 152 : 98), auth_message, 0xC0CDE4, 1);
        uint32_t bar = w - 80;
        round_rect(x + 40, y + (large ? 206 : 142), bar, 6, 3, 0x263855);
        round_rect(x + 40, y + (large ? 206 : 142), bar / 3, 6, 3, 0x80B9FF);
        centered(y + (large ? 260 : 184), "Nevypinejte pocitac.", 0x98AECB, 1);
        return;
    }
    if(large)centered(y+20,"EnoaOS | Přihlášení",0xD6EEFF,1);
    uint32_t avatar_y = y + (large ? 94 : 38);
    int radius = large ? 34 : 24;
    for (int dy = -radius; dy <= radius; dy++) for (int dx = -radius; dx <= radius; dx++)
        if (dx * dx + dy * dy <= radius * radius)
            console::fill_rect(center + dx, avatar_y + dy, 1, 1, mix(0x689DFF, 0x7B60CA, (dy + radius), radius * 2));
    // User silhouette instead of a terminal prompt icon.
    for (int dy = -9; dy <= 9; dy++) for (int dx = -9; dx <= 9; dx++)
        if (dx*dx + dy*dy <= 81) console::fill_rect(center + dx, avatar_y - 8 + dy, 1, 1, 0xF2F6FF);
    round_rect(center - 18, avatar_y + 5, 36, 16, 8, 0xF2F6FF);
    centered(y + (large ? 144 : 74), login_name[0] ? login_name : "Vítejte v EnoaOS", 0xFFFFFF, large ? 2 : 1);
    uint32_t field_y = y + (large ? 204 : 108), field_x = x + 32, field_w = w - 64;
    round_rect(field_x, field_y, field_w, 44, 7, 0x263751);
    console::fill_rect(field_x + 8, field_y + 42, field_w - 16, 2, 0x8ABFFF);
    if (password_field) {
        char mask[30]; unsigned n = password_chars < 28 ? password_chars : 28;
        for (unsigned i = 0; i < n; i++) mask[i] = '*'; mask[n] = 0;
        text(field_x + 16, field_y + 14, n ? mask : "Heslo", n ? 0xFFFFFF : 0x9CAFCB, 0x263751);
    } else text(field_x + 16, field_y + 14, login_name[0] ? login_name : "Uzivatelske jmeno", 0xFFFFFF, 0x263751);
    if(large){
        round_rect(field_x,field_y+58,field_w,34,9,0x285F91);
        centered(field_y+67,password_field?"Enter: přihlásit":"Enter: pokračovat",0xF0FAFF,1);
        centered(field_y+104,auth_message,0xD0E8F7,1);
    }else centered(field_y + 66, auth_message, 0xB8C9DE, 1);
    centered(y + h - 34, input_cz?"CZ QWERTZ | Ctrl+Alt+U: US":"US QWERTY | Ctrl+Alt+C: CZ", 0x8ABFFF, 1);
}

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
bool startup_welcome=false;
unsigned startup_frame=0;
void paint_startup(){
    constexpr unsigned bg=0x07121D,dim=0x18394C,teal=0x70D6E6;
    console::fill_rect(0,0,fb_w,fb_h,bg);
    int w=fb_w,h=fb_h,cx=w/2,cy=h/2-24;
    int radius=h<400?h/5:h/4;if(radius>w/5)radius=w/5;if(radius>132)radius=132;
    unsigned phase=startup_frame;
    for(int x=0;x<w;x+=48)console::fill_rect(x,0,1,h,0x0C2030);
    for(int y=0;y<h;y+=32)console::fill_rect(0,y,w,1,0x0C2030);
    // Integer radial geometry, no floating point or unbounded allocation.
    for(int dy=-radius-4;dy<=radius+4;dy++)for(int dx=-radius-4;dx<=radius+4;dx++){
        int d=dx*dx+dy*dy;
        unsigned color=0;
        if(d>=(radius-1)*(radius-1)&&d<=(radius+1)*(radius+1))color=dim;
        int r=radius-10;
        if(d>=(r-2)*(r-2)&&d<=(r+1)*(r+1)){
            unsigned sector=(dy<0?0:4)+(dx<0?0:2)+((dx<0?-dx:dx)>(dy<0?-dy:dy)?1:0);
            color=((sector+phase)%8<3)?teal:0x245568;
        }
        r=radius-22;
        if(d>=(r-1)*(r-1)&&d<=r*r)color=0x32677D;
        r=radius-28;
        if(d<=r*r)color=0x0D2433;
        if(color)console::fill_rect(cx+dx,cy+dy,1,1,color);
    }
    const int wave[]={9,15,28,44,31,16,8};
    for(int i=0;i<7;i++){
        int height=wave[(i+phase)%7]*radius/75;
        round_rect(cx+(i-3)*9-2,cy-height/2,4,height,2,teal);
    }
    auto centered=[&](int y,const char* label,unsigned color,unsigned scale){
        int n=strlen(label)*8*scale;
        if(n>w-16){scale=1;n=strlen(label)*8;}
        if(n<=w-16)scaled_text((w-n)/2,y,label,color,scale);
    };
    scaled_text(16,16,"ENOA SYSTEMS",0x74B6C7,1);
    centered(cy+radius+12,startup_welcome?"EnoaK":"EnoaOS",teal,2);
    centered(cy+radius+48,startup_welcome?"Welcome to EnoaOS.":"System ready",0xE2F4FA,1);
    centered(h-42,startup_welcome?"SESSION AUTHENTICATED":"LOCAL STARTUP",0x6593A7,1);
    int bw=w/3;
    round_rect((w-bw)/2,h-17,bw,4,2,dim);
    int progress=bw*int(phase+1)/int(console::STARTUP_FRAMES);
    if(progress>0)round_rect((w-bw)/2,h-17,progress,4,2,teal);
}
void paint_desktop() {
    if(active_overlay==Overlay::Startup){paint_startup();return;}
    for (uint32_t y = 0; y < fb_h; y++) {
        auto* line = line_ptr(y);
        for (uint32_t x = 0; x < fb_w; x++) line[x] = px(wallpaper_pixel(x,y,active_overlay==Overlay::Login));
    }
    if (active_overlay == console::Overlay::Login || active_overlay == console::Overlay::Update) {
        paint_auth();
        return;
    }
    if(active_overlay==console::Overlay::Wizard){paint_wizard();return;}
    paint_shortcuts();
    paint_desktop_items();
    // Keep the license notice on the desktop, outside the terminal contents.
    blend_watermark(0, 0, fb_w, fb_h);
    // Compose back to front; only the focused terminal may update cells
    // directly outside this full repaint.
    unsigned saved_selection=selection;
    for(unsigned i=0;i<windows.count();i++) switch(windows.at(i)) {
    case Window::Terminal: paint_terminal(); break;
    case Window::Files: paint_files(); break;
    case Window::Browser: paint_browser(); break;
    case Window::Assistant: paint_assistant(); break;
    case Window::Security: paint_security(); break;
    case Window::Tasks: paint_tasks(); break;
    case Window::Updates: paint_updates(); break;
    case Window::Settings:
        selection=settings_selection; paint_settings(); selection=saved_selection; break;
    default: break;
    }
    if(resize_window!=Window::None || snap_preview!=wm::Snap::None){
        auto b=resize_window!=Window::None?resize_preview:wm::snap_box(workspace(),snap_preview);
        constexpr unsigned c=0x8ADBE8;
        console::fill_rect(b.x,b.y,b.w,2,c);
        console::fill_rect(b.x,b.y+b.h-2,b.w,2,c);
        console::fill_rect(b.x,b.y,2,b.h,c);
        console::fill_rect(b.x+b.w-2,b.y,2,b.h,c);
    }
    if (active_overlay == Overlay::Start) paint_start();
    if(desktop_dragging&&desktop_drag>=0){
        auto b=wm::fit({mx-44,my-42,88,84},workspace());
        round_rect(b.x,b.y,b.w,b.h,8,0x6CB9D4,90);
        app_icon(b.x+18,b.y+2,desktop_items[desktop_drag].dir?1:0,52);
    }
    paint_desktop_menu();
    paint_dock();
    paint_switcher();
    paint_status();
}

} // namespace

namespace console {

void init(const enoa::Framebuffer& f) {
    fb = (uint8_t*)f.virt; fb_w = f.width; fb_h = f.height; fb_pitch = f.pitch;
    rgbx = f.format == enoa::FB_RGBX;
    backdrop_scale_x = (1024u << 10) / (fb_w ? fb_w : 1);
    backdrop_scale_y = (768u << 10) / (fb_h ? fb_h : 1);
    cancel_drag();cancel_resize();reset_desktop_items();pointer_drawn=false;pointer_on=false;
    desktop = false; visible = true;
    buttons=0; selection=settings_selection=0; windows.reset(); composing_terminal=false;file_icon_view=false;
    launcher_phase=MOTION_STEPS;title_hover=-1;
    wrap_pending=false; cursor_hidden=false;
    active_overlay = Overlay::None;
    layout();
    ready = true;
    clear();
}

uint32_t cols()   { return ncols; }
uint32_t rows()   { return nrows; }
uint32_t width()  { return fb_w; }
uint32_t height() { return fb_h; }

void fill_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t rgb) {
    if (x >= fb_w || y >= fb_h) return;
    if (w > fb_w - x) w = fb_w - x;
    if (h > fb_h - y) h = fb_h - y;
    uint32_t p = px(rgb);
    for (uint32_t yy = y; yy < y + h; yy++) {
        auto* line = line_ptr(yy);
        for (uint32_t xx = x; xx < x + w; xx++) line[xx] = p;
    }
}

void clear() {
    if (!ready) return;
    text_decoder.reset();
    for (uint32_t r = 0; r < MAX_ROWS; r++)
        for (uint32_t c = 0; c < MAX_COLS; c++) grid[r][c] = Cell{' ', fg};
    cx = 0; cy = 1; wrap_pending = false;
    repaint();
}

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
unsigned selected_item() { return selection; }

void show_login(const char* username, unsigned chars, bool secret, const char* message) {
    bool existing = desktop && active_overlay == Overlay::Login;
    // Never expose the previous account's retained windows after login.
    if(!existing) { windows.reset(); switcher=false; peek_count=0; title_hover=-1; sync_focus(); settings_selection=0;personalization=wallpaper_edit=false;personal_path[0]=0; assistant_question[0]=assistant_answer[0]=0;file_icon_view=false;cancel_drag();cancel_resize();reset_desktop_items();
        if(desktop){reset_placements();terminal_geometry(true);}
    }
    unsigned i = 0; for (; username[i] && i < sizeof(login_name) - 1; i++) login_name[i] = username[i]; login_name[i] = 0;
    i = 0; for (; message[i] && i < sizeof(auth_message) - 1; i++) auth_message[i] = message[i]; auth_message[i] = 0;
    password_chars = chars; password_field = secret;
    active_overlay = Overlay::Login;
    repaint();
}

void show_startup(bool welcome,unsigned frame){
    if(!desktop||!ready)return;
    cancel_drag();cancel_resize();desktop_menu=false;
    startup_welcome=welcome;
    startup_frame=frame<STARTUP_FRAMES?frame:STARTUP_FRAMES-1;
    active_overlay=Overlay::Startup;
    repaint();
}
void show_update(const char* message) {
    unsigned i = 0; for (; message[i] && i < sizeof(auth_message) - 1; i++) auth_message[i] = message[i]; auth_message[i] = 0;
    active_overlay = Overlay::Update;
    repaint();
}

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

void toggle_start() {
    if (!desktop || modal()) return;
    desktop_menu=false;
    if(active_overlay==Overlay::Start)sync_focus();
    else {active_overlay=Overlay::Start; selection=0;launcher_phase=0;}
    repaint();
}

void show_tasks(){
    if(!desktop||modal())return;
    open_window(Window::Tasks);repaint();
}
void set_tasks(const TaskSnapshot& snapshot){
    task_snapshot=snapshot;
    if(task_snapshot.count>TASK_ROWS_MAX)task_snapshot.count=TASK_ROWS_MAX;
}
void set_tray(const char* date,bool wifi,bool audio){
    unsigned n=0;for(;date[n]&&n+1<sizeof(date_label);n++)date_label[n]=date[n];date_label[n]=0;
    wireless_detected=wifi;audio_ready=audio;
}
void show_updates(const UpdateView& view){
    if(!desktop||modal())return;
    update_view=view;
    open_window(Window::Updates);repaint();
}
bool updates_visible(){return desktop&&windows.visible(Window::Updates);}
void show_security(SecurityResult result,const char* path){
    if(!desktop)return;
    security_result=result;
    unsigned n=0;
    for(;path&&path[n]&&n+1<sizeof security_path;n++)security_path[n]=path[n];
    security_path[n]=0;
    open_window(Window::Security);repaint();
}
void show_assistant(const char* question,const char* answer){
    if(!desktop)return;
    auto copy=[](char* dst,unsigned cap,const char* src){
        unsigned i=0;for(;src&&src[i]&&i+1<cap;i++)dst[i]=src[i];dst[i]=0;
    };
    copy(assistant_question,sizeof assistant_question,question);
    copy(assistant_answer,sizeof assistant_answer,answer);
    open_window(Window::Assistant);repaint();
}
void show_settings(const char* layout, const char* wallpaper, const char* edition, const char* version) {
    if(personalization){personalization=false;wallpaper_edit=false;settings_selection=1;}
    if (!desktop) return;
    auto copy = [](char* dst, const char* src) {
        unsigned i = 0; for (; src[i] && i < 31; i++) dst[i] = src[i]; dst[i] = 0;
    };
    copy(settings_layout, layout); copy(settings_wallpaper, wallpaper); copy(settings_edition, edition); copy(settings_version, version);
    if(!windows.opened(Window::Settings)) settings_selection=0;
    open_window(Window::Settings);
    repaint();
}

void show_personalization(const char* desktop_theme,const char* login_theme,const char* message,const char* path){
    if(!desktop||modal())return;
    if(!personalization)settings_selection=0;
    personalization=true;wallpaper_edit=path!=nullptr;
    auto copy=[](char* d,unsigned cap,const char* s){unsigned n=0;for(;s&&s[n]&&n+1<cap;n++)d[n]=s[n];d[n]=0;};
    copy(personal_desktop,sizeof personal_desktop,desktop_theme);
    copy(personal_login,sizeof personal_login,login_theme);
    copy(personal_message,sizeof personal_message,message);
    copy(personal_path,sizeof personal_path,path);
    open_window(Window::Settings);repaint();
}
bool personalization_open(){return active_overlay==Overlay::Settings&&personalization;}
void select_item(unsigned index) {
    if (active_overlay == Overlay::None) return;
    selection = index % (active_overlay == Overlay::Start ? (launcher_spacious()?10:9) : (personalization_open()?4:2));
    if(active_overlay==Overlay::Settings) settings_selection=selection;
    repaint();
}

bool animation_pending(){
    if(!ready||!desktop||modal())return false;
    return active_overlay==Overlay::Start&&launcher_phase<MOTION_STEPS;
}
void animation_tick(){
    if(!ready||!desktop||modal())return;
    if(active_overlay==Overlay::Start&&launcher_phase<MOTION_STEPS){++launcher_phase;repaint();}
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

void set_fg(uint32_t rgb) { fg = rgb; }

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

void draw_cursor(bool on) {
    if (!ready) return;
    if (!terminal_visible()) return;
    hide_pointer();
    if (on && !cursor_hidden) fill_rect(view_x + cx * CW, view_y + cy * CH + CH - 3, CW, 2, fg);
    else draw_cell(cx, cy);
    draw_pointer();
}

} // namespace console

namespace {

// xterm-like palette tuned for the dark terminal background
const uint32_t PALETTE[16] = {
    0x1F2329, 0xE06C75, 0x98C379, 0xE5C07B, 0x61AFEF, 0xC678DD, 0x56B6C2, 0xDCDFE4,
    0x5C6370, 0xFF7B86, 0xB5E890, 0xFFD787, 0x82C8FF, 0xE09CFF, 0x7FDDEA, 0xFFFFFF,
};

uint32_t color256(unsigned n) {
    if (n < 16) return PALETTE[n];
    if (n < 232) {                                     // 6x6x6 cube
        n -= 16;
        static const uint8_t level[6] = {0, 95, 135, 175, 215, 255};
        return (uint32_t)level[n / 36] << 16 | (uint32_t)level[(n / 6) % 6] << 8 | level[n % 6];
    }
    uint32_t g = 8 + (n - 232) * 10;                   // gray ramp
    return g << 16 | g << 8 | g;
}

uint32_t cell_fg() {
    uint32_t c = ansi_fg_set ? ansi_fg : fg;
    if (ansi_bold && ansi_fg_set) for (int i = 0; i < 8; i++) if (c == PALETTE[i]) return PALETTE[i + 8];
    return c;
}

Cell blank() { return Cell{' ', cell_fg(), ansi_bg}; }

uint32_t top_row() { return 1; }                       // row 0 is the status bar

void clamp_cursor() {
    if (cx >= ncols) cx = ncols ? ncols - 1 : 0;
    if (cy < top_row()) cy = top_row();
    if (cy >= nrows) cy = nrows - 1;
    wrap_pending = false;
}

void erase(uint32_t row, uint32_t from, uint32_t to) {     // columns [from, to)
    for (uint32_t c = from; c < to && c < ncols; c++) { grid[row][c] = blank(); draw_cell(c, row); }
}

void sgr(const int* p, unsigned n) {
    if (!n) { p = nullptr; }
    for (unsigned i = 0; i < (n ? n : 1); i++) {
        int v = n ? p[i] : 0;
        if (v == 0) { ansi_fg_set = false; ansi_bold = false; ansi_reverse = false; ansi_bg = DEFAULT_BG; }
        else if (v == 1) ansi_bold = true;
        else if (v == 22) ansi_bold = false;
        else if (v == 7) ansi_reverse = true;
        else if (v == 27) ansi_reverse = false;
        else if (v >= 30 && v <= 37) { ansi_fg_set = true; ansi_fg = PALETTE[v - 30]; }
        else if (v >= 90 && v <= 97) { ansi_fg_set = true; ansi_fg = PALETTE[v - 90 + 8]; }
        else if (v == 39) ansi_fg_set = false;
        else if (v >= 40 && v <= 47) ansi_bg = PALETTE[v - 40];
        else if (v >= 100 && v <= 107) ansi_bg = PALETTE[v - 100 + 8];
        else if (v == 49) ansi_bg = DEFAULT_BG;
        else if ((v == 38 || v == 48) && i + 1 < n) {
            uint32_t col;
            if (p[i + 1] == 5 && i + 2 < n) { col = color256((unsigned)p[i + 2] & 255); i += 2; }
            else if (p[i + 1] == 2 && i + 4 < n) { col = (uint32_t)(p[i + 2] & 255) << 16 | (uint32_t)(p[i + 3] & 255) << 8 | (uint32_t)(p[i + 4] & 255); i += 4; }
            else break;
            if (v == 38) { ansi_fg_set = true; ansi_fg = col; } else ansi_bg = col;
        }
    }
}

void run_csi(char final) {
    int p[16]; unsigned n = 0; bool priv = false; int cur = -1;
    for (unsigned i = 0; i < csi_len; i++) {
        char ch = csi[i];
        if (ch == '?') priv = true;
        else if (ch >= '0' && ch <= '9') cur = (cur < 0 ? 0 : cur) * 10 + (ch - '0');
        else if (ch == ';') { if (n < 16) p[n++] = cur < 0 ? 0 : cur; cur = -1; }
    }
    if (cur >= 0 || n) { if (n < 16) p[n++] = cur < 0 ? 0 : cur; }
    auto arg = [&](unsigned i, int def) { return i < n && p[i] > 0 ? p[i] : def; };
    switch (final) {
    case 'A': cy = cy > (uint32_t)arg(0, 1) ? cy - arg(0, 1) : 0; clamp_cursor(); break;
    case 'B': cy += arg(0, 1); clamp_cursor(); break;
    case 'C': cx += arg(0, 1); clamp_cursor(); break;
    case 'D': cx = cx > (uint32_t)arg(0, 1) ? cx - arg(0, 1) : 0; clamp_cursor(); break;
    case 'G': cx = arg(0, 1) - 1; clamp_cursor(); break;
    case 'd': cy = arg(0, 1); clamp_cursor(); break;
    case 'H': case 'f': cy = arg(0, 1); cx = arg(1, 1) - 1; clamp_cursor(); break;
    case 'J': {
        int mode = n ? p[0] : 0;
        if (mode == 0) { erase(cy, cx, ncols); for (uint32_t r = cy + 1; r < nrows; r++) erase(r, 0, ncols); }
        else if (mode == 1) { for (uint32_t r = top_row(); r < cy; r++) erase(r, 0, ncols); erase(cy, 0, cx + 1); }
        else for (uint32_t r = top_row(); r < nrows; r++) erase(r, 0, ncols);
        break;
    }
    case 'K': {
        int mode = n ? p[0] : 0;
        if (mode == 0) erase(cy, cx, ncols); else if (mode == 1) erase(cy, 0, cx + 1); else erase(cy, 0, ncols);
        break;
    }
    case 'm': sgr(p, n); break;
    case 's': saved_cx = cx; saved_cy = cy; break;
    case 'u': cx = saved_cx; cy = saved_cy; clamp_cursor(); break;
    case 'h': case 'l': if (priv && n && p[0] == 25) cursor_hidden = final == 'l'; break;
    default: break;
    }
}

} // namespace

namespace console {

void putc(char byte) {
    if (!ready) return;
    uint8_t b = (uint8_t)byte;
    // escape sequences first: ESC [ params final, ESC 7 / ESC 8
    if (esc == Esc::Esc) {
        if (b == '[') { esc = Esc::Csi; csi_len = 0; return; }
        if (b == '7') { saved_cx = cx; saved_cy = cy; }
        if (b == '8') { cx = saved_cx; cy = saved_cy; clamp_cursor(); }
        if (b == 'c') { ansi_fg_set = ansi_bold = ansi_reverse = false; ansi_bg = DEFAULT_BG; }
        esc = Esc::None; return;
    }
    if (esc == Esc::Csi) {
        if (b >= 0x40 && b <= 0x7E) { esc = Esc::None; hide_pointer(); run_csi((char)b); draw_pointer(); return; }
        if (csi_len < sizeof(csi)) csi[csi_len++] = (char)b; else esc = Esc::None;
        return;
    }
    if (b == 0x1B) { esc = Esc::Esc; return; }
    uint32_t c;
    if (!text_decoder.feed(b, c)) return;
    hide_pointer();
    switch (c) {
    case '\n': newline(); draw_pointer(); return;
    case '\r': cx = 0; wrap_pending = false; draw_pointer(); return;
    case '\t': do putc(' '); while (cx % 4); return;
    case 7: draw_pointer(); return;                            // bell: ignored
    case '\b':
        if (wrap_pending) {                                    // at the right margin: erase the last cell in place
            wrap_pending = false;
            grid[cy][cx] = Cell{' ', cell_fg(), ansi_bg}; draw_cell(cx, cy);
            draw_pointer(); return;
        }
        if (cx == 0 && cy > 1) { cy--; cx = ncols; }
        if (cx > 0) { cx--; grid[cy][cx] = Cell{' ', cell_fg(), ansi_bg}; draw_cell(cx, cy); }
        draw_pointer(); return;
    }
    if (wrap_pending) newline();                               // deferred wrap, like a VT100
    uint32_t f = cell_fg(), bgc = ansi_bg;
    if (ansi_reverse) { uint32_t old = f; f = bgc == DEFAULT_BG ? (desktop ? TERM_BG : wall_top) : bgc; bgc = old; }
    grid[cy][cx] = Cell{c, f, bgc};
    draw_cell(cx, cy);
    if (cx + 1 >= ncols) wrap_pending = true; else cx++;
    draw_pointer();
}

bool browser_can_scroll(){return more_lines;}
void installer_shortcut(bool live){installer_available=live;}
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
void set_indicators(const char* net,const char* clock) {
    unsigned n=0;
    while(net[n] && n+1<sizeof(net_label)){net_label[n]=net[n];++n;} net_label[n]=0;
    n=0;while(clock[n] && n+1<sizeof(clock_label)){clock_label[n]=clock[n];++n;} clock_label[n]=0;
}
void show_browser(const char* address,const char* body,const char* footer,bool editing,unsigned scroll) {
    if(!desktop) return;
    browser_address=address;browser_body=body;browser_footer=footer;
    browser_edit=editing;browser_scroll=scroll;open_window(Window::Browser);
    repaint();
}
void set_input_layout(bool cz){if(input_cz==cz)return;input_cz=cz;if(ready&&active_overlay==Overlay::Login){repaint();}}
void pointer_enable(){pointer_on=true;mx=fb_w/2;my=fb_h/2;draw_pointer();}
unsigned picked_file(){return file_selected;}
void set_file_icon_view(bool enabled){file_icon_view=enabled;update_file_page();if(desktop)repaint();}
void show_files(const char* path,const FileRow* rows,unsigned count,unsigned selected,const char* preview,const char* message,const char* input,bool profile_home,bool trash_view,bool temp_view){
 auto copy=[](char* d,const char* src,unsigned cap){unsigned i=0;for(;src[i]&&i+1<cap;i++)d[i]=src[i];d[i]=0;};
 files_home=false;file_profile_home=profile_home;file_trash_view=trash_view;file_temp_view=temp_view;
 file_editing=input!=nullptr;copy(file_input,input?input:"",sizeof(file_input));
 copy(file_path,path,sizeof(file_path));copy(file_preview,preview,sizeof(file_preview));copy(file_message,message,sizeof(file_message));
 file_count=count>128?128:count;for(unsigned i=0;i<file_count;i++)file_rows[i]=rows[i];file_selected=selected;
 update_file_page();open_window(Window::Files);repaint();}
void show_files_home(const FilesHome& info){
    if(!desktop||modal())return;
    // Only replace the untouched factory placement on spacious screens.
    // User-moved, maximized or snapped windows keep their geometry.
    auto& place=placements[unsigned(Window::Files)];
    if(fb_w>=1200&&fb_h>=700&&!place.arranged()){
        auto n=place.normal;
        if(n.x==80&&n.y==24&&n.w==int(fb_w)-160&&n.h==int(fb_h)-int(PANEL_H)-72){
            int w=int(fb_w)*68/100,h=int(fb_h)*64/100;
            auto area=workspace();
            place.reset({(int(fb_w)-w)/2,area.y+(area.h-h)/2,w,h},area);
        }
    }
    home_info=info;files_home=true;open_window(Window::Files);repaint();
}
bool files_home_visible(){return active_overlay==Overlay::Files&&home_layout();}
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
int pointer_event(int dx,int dy,uint8_t b){
 if(!desktop||!pointer_on||active_overlay==Overlay::Startup)return 0;
 int old_hover = dock_hit(mx,my);
 hide_pointer();mx+=dx;my+=dy;if(mx<0)mx=0;if(my<0)my=0;if(mx>=int(fb_w))mx=fb_w-1;if(my>=int(fb_h))my=fb_h-1;
 bool click=(b&1)&&!(buttons&1),right=(b&2)&&!(buttons&2);buttons=b;int key=0;
 if(resize_window!=Window::None){
    if(modal()||active_overlay==Overlay::Start||windows.focused()!=resize_window){
        cancel_resize();repaint();return 0;
    }
    auto id=resize_window;
    resize_preview=wm::resized(resize_origin,workspace(),resize_mask,mx-resize_x,my-resize_y,
                               minimum_width(id),minimum_height(id));
    if(!(b&1)){
        // Commit once, so dragging the terminal smaller and larger does not
        // discard text on every intermediate mouse movement.
        if(mx!=resize_x||my!=resize_y){
            placements[unsigned(id)].normal=resize_preview;
            if(id==Window::Terminal)terminal_geometry(true);
            if(id==Window::Files)update_file_page();
        }
        cancel_resize();
    }
    repaint();return 0;
 }
 if(drag!=Window::None){
    if(modal()||active_overlay==Overlay::Start||windows.focused()!=drag){
        cancel_drag();repaint();return 0;
    }
    auto id=drag;
    auto& p=placements[unsigned(id)];
    auto area=workspace();
    if(drag_restore){
        if(!(b&1)){cancel_drag();draw_pointer();return 0;}
        int ddx=mx-(drag_origin.x+grab_x),ddy=my-(drag_origin.y+grab_y);
        if(ddx*ddx+ddy*ddy<36){draw_pointer();return 0;}
        // Like Windows: the window returns to its normal size, keeping the
        // pointer at the same relative spot of the title bar.
        Surface normal=p.normal;
        p.toggle();
        grab_x=drag_origin.w?normal.w*grab_x/drag_origin.w:grab_x;
        if(grab_x>normal.w-CAPTION_W*3)grab_x=normal.w-CAPTION_W*3;
        if(grab_x<8)grab_x=8;
        drag_origin=wm::fit({mx-grab_x,my-grab_y,normal.w,normal.h},area);
        p.normal=drag_origin;
        grab_x=mx-drag_origin.x;grab_y=my-drag_origin.y;
        drag_restore=false;
        if(id==Window::Terminal)terminal_geometry(true);
        if(id==Window::Files)update_file_page();
    }
    auto target=wm::snap_target(area,mx,my,minimum_width(id),minimum_height(id));
    // Snap only after real movement; a simple click near an edge must not tile.
    if(mx==drag_origin.x+grab_x && my==drag_origin.y+grab_y)target=wm::Snap::None;
    if(b&1){
        snap_preview=target;
        p.move(mx-grab_x,my-grab_y,area);
        if(id==Window::Terminal)terminal_geometry(true);
    }else{
        if(target!=wm::Snap::None){
            p.normal=drag_origin; // restore to the rectangle before this drag
            p.snap(target);
        }else p.move(mx-grab_x,my-grab_y,area);
        cancel_drag();
        if(id==Window::Terminal)terminal_geometry(true);
        if(id==Window::Files)update_file_page();
    }
    repaint();return 0;
 }

 if(active_overlay==Overlay::Wizard) {
    auto box=wizard_box(); int x=mx-box.x,y=my-box.y;
    if(wizard_layout>=0 && y>=78 && y<122 && x>=20 && x<20+3*((box.w-40)/3)) {
        int option=(x-20)/((box.w-40)/3);
        if(hovered_option!=option || click) key=1+option;
        hovered_option=option;draw_pointer();return key;
    }
    hovered_option=-1;
    if(click && box.contains(mx,my)) {
        if(y>=box.h-48 && y<box.h-14 && x>=box.w-160 && x<box.w-20) key='\n';
        else if(y>=box.h-48 && x<70) key=27;
        else if(wizard_choices && y>=78 && y<122) key=x<box.w/2?16:14;
    }
    draw_pointer();return key;
 }
 if(desktop_drag>=0){
    if(modal()||active_overlay==Overlay::Start||unsigned(desktop_drag)>=desktop_count){
        desktop_drag=-1;desktop_dragging=false;repaint();return 0;
    }
    int dx=mx-desktop_press_x,dy=my-desktop_press_y;
    if(dx*dx+dy*dy>=36)desktop_dragging=true;
    if(b&1){if(desktop_dragging)repaint();else draw_pointer();return 0;}
    if(desktop_dragging){
        unsigned capacity=desktop_capacity();
        if(capacity>256)capacity=256;
        if(window_at(mx,my)==Window::None){
            for(unsigned slot=0;slot<capacity;slot++){
                if(!shortcut_box(5u+installer_available+slot).contains(mx,my))continue;
                for(unsigned j=0;j<desktop_count;j++)
                    if(int(j)!=desktop_drag&&desktop_slots[j]==slot)desktop_slots[j]=desktop_slots[desktop_drag];
                desktop_slots[desktop_drag]=slot;break;
            }
        }
        desktop_drag=-1;desktop_dragging=false;repaint();return 0;
    }
    // A selected item opens on its next click release; dragging never opens.
    int idx=desktop_drag;desktop_drag=-1;
    if(desktop_selected==idx){
        desktop_pending=desktop_items[idx];desktop_pending_valid=true;desktop_selected=-1;repaint();return DesktopOpen;
    }
    desktop_selected=idx;repaint();return 0;
 }
 if(!modal()){
    if(desktop_menu&&panel_menu){
        if(click){
            int event=0;
            if(desktop_menu_box.contains(mx,my)&&my>=desktop_menu_box.y+6){
                int dy=my-desktop_menu_box.y-6;
                if(dy<76&&dy%38<36)event=dy<38?TasksOpen:30;
            }
            desktop_menu=false;repaint();return event;
        }
        if(!right){repaint();return 0;}
        desktop_menu=false;
    }
    if(right&&my>=int(fb_h)-TASKBAR_H){
        if(active_overlay==Overlay::Start)sync_focus();
        desktop_selected=-1;panel_menu=true;desktop_menu=true;
        desktop_menu_box=wm::fit({mx-80,my-94,224,88},workspace());
        repaint();return 0;
    }
 }
 if(!modal() && active_overlay!=Overlay::Start){
    auto dock=dock_box();
    if(desktop_menu){
        if(click){
            int event=0;
            if(desktop_menu_box.contains(mx,my)){
                int row=(my-desktop_menu_box.y-6)/30;
                if(my>=desktop_menu_box.y+6 && row>=0 && row<5){
                    const int events[]={DesktopFolder,DesktopNewFolder,DesktopRefresh,DesktopTrash,DesktopTemp};event=events[row];
                }
            }
            desktop_menu=false;repaint();return event;
        }
        if(!right){repaint();return 0;}
        desktop_menu=false;
    }
    bool background=my<int(fb_h)-TASKBAR_H && !dock.contains(mx,my) &&
                    window_at(mx,my)==Window::None;
    if(right && !background){repaint();return 0;}
    if(right && background){
        desktop_selected=-1;
        panel_menu=false;
        desktop_menu_box=wm::fit({mx,my,200,162},workspace());
        desktop_menu=true;repaint();return 0;
    }
    if(click && background){
        int item=desktop_item_at(mx,my);
        if(item>=0){
            desktop_drag=item;desktop_press_x=mx;desktop_press_y=my;desktop_dragging=false;
            draw_pointer();return 0;
        }
        if(desktop_selected>=0){desktop_selected=-1;repaint();}
    }
 }
 if(click&&active_overlay!=Overlay::Login&&active_overlay!=Overlay::Update){
 auto dock=dock_box();
 if(dock.contains(mx,my)){
    int hit=dock_hit(mx,my);
    if(hit==TaskStart)key=31;
    else if(hit==TaskNet)key=29;
    else if(hit==TaskLang)key=30;
    else if(hit==TaskDesktop){
        // Show desktop; a second click brings the windows back.
        if(windows.count()){for(unsigned i=0;i<windows.count();i++)peek_saved[i]=windows.at(i);peek_count=windows.count();windows.minimize_all();}
        else{for(unsigned i=0;i<peek_count;i++)if(windows.opened(peek_saved[i]))windows.show(peek_saved[i]);peek_count=0;}
        sync_focus();repaint();return 0;
    }
    else if(hit>=TaskItem){
        unsigned list[TASK_APP_COUNT],n=task_items(list),idx=unsigned(hit-TaskItem);
        if(idx<n){
            const auto& a=TASK_APPS[list[idx]];
            if(task_running(a)){
                // Taskbar button: focused window minimizes, any other comes to the front.
                if(task_focused(a)&&windows.visible(a.win))windows.minimize(a.win);
                else windows.show(a.win);
                peek_count=0;sync_focus();repaint();return 0;
            }
            key=a.key;
        }
    }
 }
 else if(active_overlay!=Overlay::Start && window_at(mx,my)!=Window::None && window_at(mx,my)!=windows.focused()) {
    int caption=title_button_at(mx,my);
    open_window(window_at(mx,my)); // a click raises the background window
    if(caption>=0){
        title_hover=-1;
        if(caption%4==0)close_focused();else if(caption%4==1)toggle_maximize_focused();else minimize_focused();
    }
    repaint(); return 0;
 }
 else if((key=exposed_shortcut(mx,my))!=0) { /* launch on uncovered desktop */ }
 else if(active_overlay!=Overlay::Start && window_at(mx,my)!=Window::None &&
         !placements[unsigned(windows.focused())].arranged() &&
         wm::resize_edges(window_box(windows.focused()),mx,my)){
    resize_window=windows.focused();
    resize_origin=resize_preview=window_box(resize_window);
    resize_mask=wm::resize_edges(resize_origin,mx,my);
    resize_x=mx;resize_y=my;repaint();return 0;
 }
 else if(active_overlay!=Overlay::Start && window_at(mx,my)!=Window::None &&
         my<window_box(windows.focused()).y+int(TITLE_H)) {
    auto id=windows.focused(); auto box=window_box(id);
    int xx=mx-box.x, yy=my-box.y;
    int caption=title_button_at(mx,my);
    uint64_t now=uptime_ms();
    bool second=enoa_uptime_ms && title_click_window==id && now-title_click_ms<=500 &&
                (mx-title_click_x)*(mx-title_click_x)+(my-title_click_y)*(my-title_click_y)<=36;
    title_click_window=id;title_click_ms=now;title_click_x=mx;title_click_y=my;
    if(caption>=0){
        title_hover=-1;title_click_window=Window::None;
        if(caption%4==0)close_focused();else if(caption%4==1)toggle_maximize_focused();else minimize_focused();
    }
    else if(second){title_click_window=Window::None;toggle_maximize_focused();}   // double-click on the title
    else{
        drag=id;drag_origin=box;grab_x=xx;grab_y=yy;snap_preview=wm::Snap::None;
        drag_restore=placements[unsigned(id)].arranged();
    }
 }
 else if(active_overlay==Overlay::Files){
 auto box=window_box(Window::Files);int x=box.x,y=box.y,w=box.w,h=box.h;
 if(home_layout()){
    if(mx>=x+16&&mx<x+184&&my>=y+166&&my<y+166+int(profile::QUICK_COUNT)*28){
        unsigned i=(my-y-166)/28;if(home_info.folders&(1u<<i))key=profile::FOLDERS[i].key;
    }else if(mx>=x+16&&mx<x+184&&my>=y+366&&my<y+404)key=FilesList;
    else if(home_volume(box).contains(mx,my))key=24;
    else if(home_security(box).contains(mx,my))key=SecurityOpen;
    else for(unsigned i=0;i<5;i++)if(home_tile(box,i).contains(mx,my)&&(home_info.folders&(1u<<home_order[i]))){key=profile::FOLDERS[home_order[i]].key;break;}
    draw_pointer();return key;
 }
 if(mx>=x&&mx<x+w&&my>=y&&my<y+h){
 if(my>=y+36&&my<y+68){int xx=mx-x;if(xx<112)key='\b';else if(xx<216)key=18;else if(file_trash_view||file_temp_view){if(file_trash_view&&xx<300)key=FileRestore;else if(xx<(file_trash_view?368:300))key=FileDelete;else if(w>=600&&xx>=392&&xx<504)key=FileClear;}else if(w>=600){if(xx<320)key=15;else if(xx<432)key=3;else if(xx<512)key=22;else if(xx<600)key=FileTrash;}else if(xx<304)key=FileTrash;}
 else if(!file_editing&&!file_preview[0]&&w>=600&&h>=242&&my>=y+72&&my<y+100&&mx>=x+w-64){file_icon_view=!file_icon_view;update_file_page();repaint();return 0;}
 else if(files_sidebar_width()&&mx<x+int(files_sidebar_width())&&my>=y+108){
    if(my>=y+int(PLACE_TOP)){
        unsigned place=(my-y-PLACE_TOP)/PLACE_H;
        if(place<files_place_count())key=files_place_key(place);
    }
 }
 else if(my>=y+108&&my<y+h-42&&!file_preview[0]&&!file_editing){unsigned row=(my-y-108)/28+file_offset;
 if(files_grid_active()){unsigned columns=files_grid_columns(),cell=(w-files_sidebar_width())/columns;unsigned col=(mx-x-files_sidebar_width())/cell;if(col>=columns)col=columns-1;row=file_offset+((my-y-108)/92)*columns+col;}
 if(row<file_count&&row<file_offset+files_page()){if(row==file_selected)key='\n';else{file_selected=row;key=25;}}}
 }
 }else if(active_overlay==Overlay::Start&&launcher_spacious()){
    auto b=launcher_box();
    if(!b.contains(mx,my)){sync_focus();repaint();}
    else{
        for(unsigned i=0;i<8;i++)if(launcher_tile(b,i).contains(mx,my)){selection=launcher_order[i];key='\n';break;}
        if(launcher_dashboard())for(unsigned i=0;i<3;i++)if(launcher_quick(b,i).contains(mx,my)){selection=launcher_quick_order[i];key='\n';break;}
        for(unsigned i=0;i<2;i++)if(launcher_action(b,i).contains(mx,my)){selection=i?3:2;key='\n';break;}
    }
 }
 else if(active_overlay==Overlay::Start){auto b=launcher_box();int cy=b.y+(b.h>200?84:48),cw=(b.w-56)/4,ch=b.h>200?92:66;
 if(b.contains(mx,my)){if(my>=b.y+12&&my<b.y+40&&mx>=b.x+b.w-216&&mx<b.x+b.w-16){selection=mx>=b.x+b.w-112?6:7;key='\n';}
 else if(my>=cy&&my<cy+ch){for(unsigned i=0;i<4;i++)if(mx>=b.x+16+int(i)*(cw+8)&&mx<b.x+16+int(i)*(cw+8)+cw){unsigned order[]={0,4,5,1};selection=order[i];key='\n';}}
 else if(my>=b.y+b.h-44&&my<b.y+b.h-16){int fw=(b.w-48)/3;
    if(mx>=b.x+16&&mx<b.x+16+fw){selection=8;key='\n';}
    else if(mx>=b.x+24+fw&&mx<b.x+24+2*fw){selection=2;key='\n';}
    else if(mx>=b.x+32+2*fw&&mx<b.x+32+3*fw){selection=3;key='\n';}}}
 else {sync_focus();repaint();}}
 else if(active_overlay==Overlay::Updates){
    auto box=window_box(Window::Updates);
    const int events[]={UpdatesCheck,UpdatesDownload,UpdatesChannel};
    for(unsigned i=0;i<3;i++)if(updates_button(box,i).contains(mx,my)&&update_button_enabled(i)){key=events[i];break;}
 }
 else if(active_overlay==Overlay::Security){
    if(security_scan_button(window_box(Window::Security)).contains(mx,my)&&security_result!=SecurityResult::Scanning)
        key=SecurityScan;
 }
 else if(active_overlay==Overlay::Assistant){
    auto box=window_box(Window::Assistant);
    const int events[]={AssistantVersion,AssistantMemory,AssistantProject};
    for(unsigned i=0;i<3;i++)if(assistant_card(box,i).contains(mx,my)){key=events[i];break;}
 }
 else if(active_overlay==Overlay::Settings){
    auto box=window_box(Window::Settings);
    if(box.contains(mx,my)){
        int yy=my-box.y;
        if(personalization){
            if(!wallpaper_edit&&yy>=36&&yy<156&&(yy-36)%30<27){selection=settings_selection=(yy-36)/30;key='\n';}
            draw_pointer();return key;
        }
        int first=box.h<232?62:72,second=box.h<232?112:136;
        if(yy>=first&&yy<first+28){selection=settings_selection=0;key='\n';}
        else if(yy>=second&&yy<second+28){selection=settings_selection=1;key='\n';}
        else {int third=box.h<232?162:200;if(yy>=third&&yy<third+28){selection=settings_selection=2;key='\n';}}
    }
 }
 else if(active_overlay==Overlay::Browser) {
    auto w=browser_box();
    if(w.contains(mx,my)) {
        if(my>=w.y+36 && my<w.y+72) key=mx<w.x+56?6:mx>=w.x+w.w-62?7:12;
        else if(my>=w.y+w.h-34) key=mx<w.x+w.w/2?'\t':'\n';
    }
 }

 }
 int menu_hover=-1;                                  // Start menu entries light up under the pointer
 if(active_overlay==Overlay::Start&&launcher_dashboard()){
    auto lb=launcher_box();
    for(unsigned i=0;i<8;i++)if(launcher_tile(lb,i).contains(mx,my))menu_hover=int(i);
    for(unsigned i=0;i<3;i++)if(launcher_quick(lb,i).contains(mx,my))menu_hover=10+int(i);
    for(unsigned i=0;i<2;i++)if(launcher_action(lb,i).contains(mx,my))menu_hover=20+int(i);
 }
 static int start_hover=-1;
 bool menu_changed=menu_hover!=start_hover;start_hover=menu_hover;
 int caption_hover=(!modal()&&active_overlay!=Overlay::Start&&drag==Window::None&&resize_window==Window::None)?title_button_at(mx,my):-1;
 bool caption_changed=caption_hover!=title_hover;
 title_hover=caption_hover;
 if(active_overlay!=Overlay::Login && active_overlay!=Overlay::Update && (old_hover!=dock_hit(mx,my)||caption_changed||menu_changed))
     repaint();
 else draw_pointer();
 return key;
}

void write(const char* s) { while (*s) putc(*s++); }

bool program_hid_cursor() { return cursor_hidden; }

// After a program: no colors, hidden cursor or half-read escape sequence left behind.
void reset_attributes() {
    esc = Esc::None;
    ansi_fg_set = ansi_bold = ansi_reverse = cursor_hidden = false;
    ansi_bg = DEFAULT_BG;
}

}
