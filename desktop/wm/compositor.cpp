// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Composition of the desktop: wallpaper, windows, taskbar, overlays.
#include "../internal.h"

namespace desk {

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

} // namespace desk
