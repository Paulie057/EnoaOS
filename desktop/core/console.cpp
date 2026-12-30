// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Framebuffer set-up and size queries (console:: API).
#include "../internal.h"

namespace console {
using namespace desk;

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

} // namespace console
