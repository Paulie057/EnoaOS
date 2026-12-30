// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Drawing: text, wallpapers, rounded rectangles, shadows, menu rows.
#include "../internal.h"

namespace desk {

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
void round_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t radius, uint32_t color, unsigned alpha) {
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
void menu_item(uint32_t x, uint32_t y, uint32_t width, const char* label, unsigned index) {
    uint32_t bg = selection == index ? 0x294D70 : TERM_BG;
    round_rect(x, y, width, 28, 6, bg);
    text(x + 12, y + 6, label, selection == index ? 0xFFFFFF : 0xB8C9DE, bg);
}

} // namespace desk
