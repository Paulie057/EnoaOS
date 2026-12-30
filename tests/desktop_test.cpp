// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Host-side framebuffer tests: no firmware, hardware or privileged instructions.
#include <cassert>
#include <cstdio>
#include <vector>
#include "../kernel/drivers/console.h"

static void check_mode(uint32_t w, uint32_t h, uint32_t format) {
    constexpr uint32_t SENTINEL = 0xDEADBEEF;
    const uint32_t pitch = w + 8;
    std::vector<uint32_t> pixels(pitch * h + 32, SENTINEL);
    enoa::Framebuffer fb{};
    fb.virt = (uint64_t)(pixels.data() + 16);
    fb.width = w; fb.height = h; fb.pitch = pitch * 4;
    fb.bpp = 32; fb.format = format;
    console::init(fb);
    console::set_watermark(nullptr, nullptr);
    console::set_status("EnoaOS Free", "RAM 64 MiB");
    console::set_desktop(true);
    bool desktop = w >= 400 && h >= 300;
    assert(console::desktop_enabled() == desktop);
    console::write("Enoa Terminal\nhello\n");
    const auto visible = pixels;
    console::show_terminal(false);
    auto hidden = pixels;
    console::show_terminal(true);
    assert(pixels == visible); // restore must retain every glyph and colour
    if (desktop) {
        console::show_login("paulie", 3, true, "Prihlaste se heslem");
        const auto login = pixels;
        console::draw_cursor(true);
        console::set_status("Changed background status", "timer tick");
        assert(pixels == login); // no terminal cursor or status bar over login
        console::show_update("Overuji podpis aktualizace...");
        assert(pixels != login);
        const auto update = pixels;
        console::set_status("EnoaOS Free", "RAM 64 MiB");
        assert(pixels == update);
        console::show_terminal(true); assert(pixels == visible);
        console::toggle_start();
        assert(console::overlay() == console::Overlay::Start);
        const auto start = pixels;
        console::draw_cursor(true);
        assert(pixels == start); // terminal cursor cannot paint over the launcher
        console::select_item(3); assert(console::selected_item() == 3);
        assert(pixels != start); // moving selection changes the rendered menu
        console::toggle_start(); assert(pixels == visible);
        console::show_settings("CZ QWERTZ", "default", "Free");
        assert(console::overlay() == console::Overlay::Settings);
        console::select_item(1); assert(console::selected_item() == 1);
        console::show_settings("US QWERTY", "aurora", "EnoaSoft");
        auto before_version=pixels;
        console::show_settings("US QWERTY", "aurora", "EnoaSoft", "0.9.0 Genesis");
        if(w>=532) assert(pixels!=before_version);
        assert(console::selected_item() == 1); // refresh keeps keyboard focus
        console::close_focused(); assert(console::terminal_visible());
        assert(pixels == visible);
        console::show_security(console::SecurityResult::NotScanned);
        assert(console::overlay()==console::Overlay::Security);
        auto security_frame=pixels;
        console::show_security(console::SecurityResult::TestMatch);
        assert(pixels!=security_frame);
        auto result_frame=pixels;
        console::show_security(console::SecurityResult::TestMatch,"/match.txt");
        assert(pixels!=result_frame);
        console::show_security(console::SecurityResult::Scanning,"/match.txt");
        assert(console::overlay()==console::Overlay::Security);
        console::minimize_focused();
        assert(console::activate_window(console::Overlay::Security));
        console::close_focused();
        assert(!console::activate_window(console::Overlay::Security));
        assert(pixels==visible);
    }
    console::show_terminal(false);
    hidden = pixels;
    if (desktop) {
        console::write("output while minimized\n");
        console::draw_cursor(true);
        console::draw_cursor(false);
        assert(pixels == hidden); // background output never paints over the desktop
    }
    console::show_terminal(true);
    console::clear();
    const auto empty = pixels;
    console::write("\xC4\x8D\xC5\xAF\xE2\x82\xAC"); // c-caron, u-ring, euro
    assert(pixels != empty); // the generated font must contain nonempty glyphs
    console::write("\b\b\b");
    assert(pixels == empty); // each Unicode character occupies exactly one cell
    // Backspace across an automatic wrap removes the preceding cell too.
    for (uint32_t i = 0; i < console::cols(); i++) console::putc('a');
    for (uint32_t i = 0; i < console::cols(); i++) console::putc('\b');
    assert(pixels == empty);
    const auto before_scroll = pixels;
    for (int i = 0; i < 180; i++) console::write("scroll test\n");
    if (desktop) {
        for (uint32_t y = 0; y < h; y++) {
            for (uint32_t x = 0; x < w; x++) {
                if (y < 64 || y >= h - 40 || x < 16 || x >= w - 16)
                    assert(pixels[16 + y * pitch + x] == before_scroll[16 + y * pitch + x]);
            }
        }
    }
    console::set_watermark("Aktivujte EnoaOS", "Edice Free");
    console::set_wallpaper(0x14213D, 0x05070D);
    console::clear();
    console::set_desktop(false);
    console::write("fallback console\n");
    // Clip untrusted drawing coordinates and sizes without integer wraparound.
    console::fill_rect(w - 1, h - 1, 0xFFFFFFFF, 0xFFFFFFFF, 0x123456);
    console::fill_rect(0xFFFFFFFF, 0xFFFFFFFF, 80, 80, 0);
    for (uint32_t y = 0; y < h; y++)
        for (uint32_t x = w; x < pitch; x++) assert(pixels[16 + y * pitch + x] == SENTINEL);
    for (int i = 0; i < 16; i++) {
        assert(pixels[i] == SENTINEL);
        assert(pixels[16 + pitch * h + i] == SENTINEL);
    }
}

// Regression coverage for desktop interaction and Unicode file previews.
static void check_interaction(uint32_t w, uint32_t h) {
    constexpr uint32_t GUARD = 0xDEADBEEF;
    const unsigned pitch = w+8;
    std::vector<uint32_t> pixels(pitch*h+32, GUARD);
    enoa::Framebuffer fb{};
    fb.virt = (uint64_t)(pixels.data()+16);
    fb.width=w; fb.height=h; fb.pitch=pitch*4; fb.bpp=32; fb.format=enoa::FB_BGRX;
    console::init(fb);
    console::set_watermark(nullptr,nullptr);
    console::set_desktop(true);
    console::pointer_enable();
    console::pointer_event(-2000,-2000,0);
    console::pointer_event(0,100,0);
    const auto empty=pixels;
    console::write("a\b");
    assert(pixels==empty); // Backspace must restore the pointer as well as the cell.
    for(unsigned i=0;i<console::cols();i++)console::putc('a');
    console::clear();
    console::putc('X');
    const auto after_clear=pixels;
    console::clear();
    console::putc('X');
    assert(pixels==after_clear); // Clear must also reset deferred wrap.
    console::show_settings("CZ QWERTZ","default","Free");
    unsigned sw=w>=800?640:w-32, sx=(w-sw)/2, sy=h>=320?32:12;
    console::pointer_event(-2000,-2000,0);
    console::pointer_event(sx+sw-23,sy+16,1);
    assert(console::overlay()==console::Overlay::None && console::terminal_visible());
    console::pointer_event(0,0,0);
    console::pointer_event(-2000,-2000,0);

    console::FileRow row{};
    console::show_files("/",&row,1,0,"čA","");
    const auto czech=pixels;
    console::show_files("/",&row,1,0,"xA","");
    const auto ascii=pixels;
    console::show_files("/",&row,1,0,"  ","");
    const unsigned x=(w>=800?80:16)+24, y=24+112;
    bool different=false, nonempty=false, second_nonempty=false;
    for(unsigned dy=0;dy<16;dy++)for(unsigned dx=0;dx<8;dx++){
        unsigned i=16+(y+dy)*pitch+x+dx;
        different |= czech[i]!=ascii[i];
        nonempty |= czech[i]!=pixels[i];
        second_nonempty |= czech[i+8]!=pixels[i+8];
        assert(czech[i+8]==ascii[i+8]); // One Unicode codepoint occupies one cell.
    }
    assert(different && nonempty && second_nonempty);
    for(unsigned y=0;y<h;y++)for(unsigned x=w;x<pitch;x++)
        assert(pixels[16+y*pitch+x]==GUARD);
    for(unsigned i=0;i<16;i++){
        assert(pixels[i]==GUARD);
        assert(pixels[16+pitch*h+i]==GUARD);
    }
}

static void check_window_composition() {
    constexpr unsigned w=1280,h=800,pitch=w+8;
    constexpr uint32_t guard=0xDEADBEEF;
    std::vector<uint32_t> p(pitch*h+32,guard);
    enoa::Framebuffer fb{};
    fb.virt=(uint64_t)(p.data()+16);fb.width=w;fb.height=h;fb.pitch=pitch*4;fb.bpp=32;fb.format=enoa::FB_BGRX;
    console::init(fb);console::set_watermark(nullptr,nullptr);console::set_desktop(true);
    console::write("retained terminal");
    console::FileRow row{};
    console::show_files("/Users/test",&row,1,0,"","test");
    console::show_settings("CZ","default","Free");
    console::select_item(1);
    assert(console::overlay()==console::Overlay::Settings);
    auto before=p;
    console::write(" background output");
    console::draw_cursor(true);
    assert(p==before); // background output never damages the focused app
    console::pointer_enable();
    auto click=[](int x,int y){
        console::pointer_event(-2000,-2000,0);
        int key=console::pointer_event(x,y,1);
        console::pointer_event(0,0,0);
        return key;
    };
    assert(click(100,100)==0);
    assert(console::overlay()==console::Overlay::Files);
    assert(click(66,100)==0);
    assert(console::terminal_visible());
    console::minimize_focused();
    assert(console::overlay()==console::Overlay::Files);
    assert(console::activate_window(console::Overlay::Settings));
    assert(console::selected_item()==1);
    console::toggle_start();console::toggle_start();
    assert(console::overlay()==console::Overlay::Settings && console::selected_item()==1);
    // Move Settings, then use its relocated controls.
    console::pointer_event(-2000,-2000,0);
    console::pointer_event(350,48,1);
    console::pointer_event(80,50,1);
    console::pointer_event(0,0,0);
    assert(click(420,82+82)=='\n');
    assert(console::selected_item()==0);
    assert(click(400+640-23,82+16)==0);
    assert(console::overlay()==console::Overlay::Files);
    assert(!console::activate_window(console::Overlay::Settings));

    console::show_browser("enoa:start","Test","",false,0);
    console::pointer_event(-2000,-2000,0);
    console::pointer_event(250,30,1);
    console::pointer_event(60,10,1);
    console::pointer_event(0,0,0);
    assert(click(380,70)==12); // relocated browser address bar
    assert(click(280+840-115,26+16)==0); // minimize via title button
    assert(console::overlay()==console::Overlay::Files);
    assert(console::activate_window(console::Overlay::Browser));
    assert(click(280+840-23,26+16)==0);
    assert(console::overlay()==console::Overlay::Files);
    console::show_terminal(false);
    assert(!console::terminal_visible());
    assert(console::activate_window(console::Overlay::Files));
    console::show_login("new-user",0,false,"");
    assert(!console::activate_window(console::Overlay::Files));
    console::show_terminal(true);
    assert(!console::activate_window(console::Overlay::Files)); // no cross-session restore
    for(unsigned y=0;y<h;y++)for(unsigned x=w;x<pitch;x++)assert(p[16+y*pitch+x]==guard);
    for(unsigned i=0;i<16;i++){assert(p[i]==guard);assert(p[16+pitch*h+i]==guard);}
}

static void check_resize() {
    constexpr unsigned w=1280,h=800,pitch=w+8;
    constexpr uint32_t guard=0xDEADBEEF;
    std::vector<uint32_t> p(pitch*h+32,guard);
    enoa::Framebuffer fb{};
    fb.virt=(uint64_t)(p.data()+16);fb.width=w;fb.height=h;fb.pitch=pitch*4;fb.bpp=32;fb.format=enoa::FB_BGRX;
    console::init(fb);console::set_watermark(nullptr,nullptr);console::set_desktop(true);
    console::write("retained text");
    console::pointer_enable();
    unsigned cols=console::cols(),rows=console::rows();
    int tw=1152,th=640;
    // The normal Terminal rectangle at 1280x800 is x=64,y=40,w=1152,h=640.
    console::pointer_event(-2000,-2000,0);
    console::pointer_event(64+tw-2,40+th-2,1);
    console::pointer_event(-160,-96,1);
    assert(console::cols()==cols && console::rows()==rows); // preview only
    console::pointer_event(0,0,0);
    assert(console::cols()==cols-20 && console::rows()==rows-6);
    console::toggle_maximize_focused();
    console::toggle_maximize_focused();
    assert(console::cols()==cols-20 && console::rows()==rows-6);
    for(unsigned y=0;y<h;y++)for(unsigned x=w;x<pitch;x++)assert(p[16+y*pitch+x]==guard);
    for(unsigned i=0;i<16;i++){assert(p[i]==guard);assert(p[16+pitch*h+i]==guard);}
}

static void check_desktop_items() {
    constexpr unsigned w=1280,h=800,pitch=w+8;
    constexpr uint32_t guard=0xDEADBEEF;
    std::vector<uint32_t> p(pitch*h+32,guard);
    enoa::Framebuffer fb{};
    fb.virt=(uint64_t)(p.data()+16);fb.width=w;fb.height=h;fb.pitch=pitch*4;fb.bpp=32;fb.format=enoa::FB_BGRX;
    console::init(fb);console::set_watermark(nullptr,nullptr);console::set_desktop(true);
    console::show_terminal(false);
    const auto empty=p;
    console::FileRow items[]={{"Projects",true},{"poznámky.txt",false}};
    console::set_desktop_items(items,2);
    assert(p!=empty);
    console::pointer_enable();
    auto click=[](int x,int y,int button=1){
        console::pointer_event(-2000,-2000,0);
        int event=console::pointer_event(x,y,button);
        int released=console::pointer_event(0,0,0);
        return event?event:released;
    };
    console::FileRow picked{};
    assert(click(56,480)==0);
    assert(!console::take_desktop_item(picked));
    assert(click(56,480)==console::DesktopOpen);
    assert(console::take_desktop_item(picked) && picked.dir);
    assert(!console::take_desktop_item(picked));
    // Move the first icon from slot 5 to the next column, without opening.
    console::pointer_event(-2000,-2000,0);
    console::pointer_event(56,480,1);
    console::pointer_event(92,-440,1);
    assert(console::pointer_event(0,0,0)==0);
    assert(!console::take_desktop_item(picked));
    assert(click(56,480)==0);
    assert(click(148,70)==0);
    assert(click(148,70)==console::DesktopOpen);
    assert(console::take_desktop_item(picked)&&picked.dir);
    assert(click(56,570)==0);
    assert(click(56,570)==console::DesktopOpen);
    assert(console::take_desktop_item(picked) && !picked.dir);
    assert(click(500,400,2)==0);
    assert(click(520,420)==console::DesktopFolder);
    assert(click(500,400,2)==0);
    assert(click(520,450)==console::DesktopNewFolder);
    assert(click(500,400,2)==0);
    assert(click(520,480)==console::DesktopRefresh);
    assert(click(500,400,2)==0);
    assert(click(520,510)==console::DesktopTrash);
    assert(click(500,400,2)==0);
    assert(click(520,540)==console::DesktopTemp);
    assert(click(500,400,2)==0);
    assert(click(300,300)==0);
    console::show_login("test",0,false,"");
    assert(click(56,480)==0 && !console::take_desktop_item(picked));
    console::show_terminal(true);console::show_terminal(false);
    assert(click(56,480)==0 && !console::take_desktop_item(picked));
    for(unsigned y=0;y<h;y++)for(unsigned x=w;x<pitch;x++)assert(p[16+y*pitch+x]==guard);
    for(unsigned i=0;i<16;i++){assert(p[i]==guard);assert(p[16+pitch*h+i]==guard);}
}

static void check_files_grid_and_animation(){
    constexpr unsigned w=1280,h=800,pitch=w+8;
    constexpr uint32_t guard=0xDEADBEEF;
    std::vector<uint32_t> p(pitch*h+32,guard);
    enoa::Framebuffer fb{};
    fb.virt=(uint64_t)(p.data()+16);fb.width=w;fb.height=h;fb.pitch=pitch*4;fb.bpp=32;fb.format=enoa::FB_BGRX;
    console::init(fb);console::set_watermark(nullptr,nullptr);console::set_desktop(true);
    console::show_terminal(false);
    console::pointer_enable();
    auto click=[](int x,int y){
        console::pointer_event(-2000,-2000,0);
        int e=console::pointer_event(x,y,1);
        console::pointer_event(0,0,0);return e;
    };
    console::FileRow entries[]={{"Desktop",true},{"Documents",true},{"test.txt",false}};
    console::show_files("/Users/demo",entries,3,0,"","test",nullptr,true);
    auto list=p;
    assert(click(1160,108)==0); // icon-grid toggle
    assert(p!=list);
    assert(click(436,156)==25); // second grid cell
    assert(console::picked_file()==1);
    assert(click(630,76)==console::FileTrash);
    console::show_files("/Users/demo/Trash",entries,3,0,"","test",nullptr,false,true);
    assert(click(330,76)==console::FileRestore);
    assert(click(400,76)==console::FileDelete);
    console::show_files("/Users/demo/Temp",entries,3,0,"","test",nullptr,false,false,true);
    assert(click(330,76)==console::FileDelete);
    console::show_terminal(false);
    // The taskbar has no idle animation: hovering repaints once, ticks change nothing.
    console::pointer_event(-2000,-2000,0);
    console::pointer_event(70,775,0);
    const auto steady=p;
    console::animation_tick();assert(p==steady);
    assert(!console::animation_pending());
    console::toggle_start();
    const auto first=p;
    console::animation_tick();assert(p!=first);
    for(int i=0;i<4;i++)console::animation_tick();
    const auto settled=p;console::animation_tick();assert(p==settled);
    for(unsigned y=0;y<h;y++)for(unsigned x=w;x<pitch;x++)assert(p[16+y*pitch+x]==guard);
    for(unsigned i=0;i<16;i++){assert(p[i]==guard);assert(p[16+pitch*h+i]==guard);}
}

static void check_snap() {
    constexpr unsigned w=1280,h=800,pitch=w+8;
    constexpr uint32_t guard=0xDEADBEEF;
    std::vector<uint32_t> p(pitch*h+32,guard);
    enoa::Framebuffer fb{};
    fb.virt=(uint64_t)(p.data()+16);fb.width=w;fb.height=h;fb.pitch=pitch*4;fb.bpp=32;fb.format=enoa::FB_BGRX;
    console::init(fb);console::set_watermark(nullptr,nullptr);console::set_desktop(true);
    console::write("developer workspace");
    console::pointer_enable();
    auto gesture=[](int x,int y,int dest_x,int dest_y) {
        console::pointer_event(-2000,-2000,0);
        console::pointer_event(x,y,1);
        console::pointer_event(dest_x-x,dest_y-y,1);
        console::pointer_event(0,0,0);
    };
    unsigned cols=console::cols(),rows=console::rows();
    gesture(140,56,0,200);
    assert(console::cols()==(w/2-16)/8 && console::rows()>=rows);
    console::FileRow entry{};
    entry.name[0]='A';entry.dir=true;
    console::show_files("/Users/demo/Projects",&entry,1,0,"","test");
    gesture(140,40,w-1,200);
    assert(console::overlay()==console::Overlay::Files);
    // Each half can be focused independently.
    gesture(100,160,100,160);
    assert(console::terminal_visible());
    gesture(900,160,900,160);
    assert(console::overlay()==console::Overlay::Files);
    console::toggle_maximize_focused(); // restore snapped Files
    console::close_focused();
    assert(console::terminal_visible());
    console::toggle_maximize_focused();
    assert(console::cols()==cols && console::rows()==rows);
    // A top-edge drag maximizes, then restores normal geometry.
    gesture(140,56,640,12);
    assert(console::cols()==(w-16)/8);
    console::toggle_maximize_focused();
    assert(console::cols()==cols && console::rows()==rows);
    for(unsigned y=0;y<h;y++)for(unsigned x=w;x<pitch;x++)assert(p[16+y*pitch+x]==guard);
    for(unsigned i=0;i<16;i++){assert(p[i]==guard);assert(p[16+pitch*h+i]==guard);}
}

static void check_maximize(unsigned w,unsigned h,unsigned format) {
    constexpr uint32_t guard=0xDEADBEEF;
    unsigned pitch=w+8;
    std::vector<uint32_t> p(pitch*h+32,guard);
    enoa::Framebuffer fb{};
    fb.virt=(uint64_t)(p.data()+16);fb.width=w;fb.height=h;fb.pitch=pitch*4;fb.bpp=32;fb.format=format;
    console::init(fb);console::set_watermark(nullptr,nullptr);console::set_desktop(true);
    console::write("retained text");
    const auto normal=p;
    unsigned cols=console::cols(),rows=console::rows();
    console::toggle_maximize_focused();
    assert(console::cols()>=cols && console::rows()>=rows);
    assert(p!=normal);
    console::toggle_maximize_focused();
    assert(console::cols()==cols && console::rows()==rows && p==normal);
    console::toggle_maximize_focused();
    console::minimize_focused();
    assert(console::activate_window(console::Overlay::None));
    assert(console::cols()>=cols && console::rows()>=rows);
    console::toggle_maximize_focused();
    assert(p==normal);

    console::FileRow entries[40]{};
    for(unsigned i=0;i<40;i++){entries[i].name[0]='A'+i%26;entries[i].dir=true;}
    console::show_files("/Users/test",entries,40,35,"","test");
    const auto files=p;
    console::toggle_maximize_focused();
    assert(console::picked_file()==35 && p!=files);
    console::toggle_maximize_focused();
    assert(p==files);
    console::close_focused();

    console::show_browser("enoa:start","Test","",false,0);
    const auto web=p;
    console::toggle_maximize_focused();
    assert(p!=web);
    console::toggle_maximize_focused();
    assert(p==web);
    console::close_focused();

    console::show_settings("CZ","default","Free");
    console::select_item(1);
    const auto settings=p;
    console::toggle_maximize_focused();
    assert(console::selected_item()==1 && p!=settings);
    console::toggle_maximize_focused();
    assert(p==settings);
    console::pointer_enable();
    auto click=[](int x,int y){
        console::pointer_event(-2000,-2000,0);
        int key=console::pointer_event(x,y,1);
        console::pointer_event(0,0,0);
        return key;
    };
    unsigned sw=w>=800?640:w-32, sx=(w-sw)/2, sy=h>=320?32:12;
    assert(click(sx+sw-69,sy+16)==0);   // maximize caption button
    assert(click(w-69,16)==0);          // restore from the maximized title bar
    assert(click(sx+sw-23,sy+16)==0);   // close
    assert(console::terminal_visible());
    for(unsigned y=0;y<h;y++)for(unsigned x=w;x<pitch;x++)assert(p[16+y*pitch+x]==guard);
    for(unsigned i=0;i<16;i++){assert(p[i]==guard);assert(p[16+pitch*h+i]==guard);}
}

static void check_assistant(unsigned w,unsigned h){
    unsigned pitch=w+8;constexpr uint32_t guard=0xDEADBEEF;
    std::vector<uint32_t> p(pitch*h+32,guard);
    enoa::Framebuffer fb{};
    fb.virt=(uint64_t)(p.data()+16);fb.width=w;fb.height=h;fb.pitch=pitch*4;fb.bpp=32;fb.format=enoa::FB_BGRX;
    console::init(fb);console::set_watermark(nullptr,nullptr);console::set_desktop(true);
    console::write("terminal background");
    console::show_assistant("Jak dopadl build?","Projekt: demo\nC build 0 | run 0");
    assert(console::overlay()==console::Overlay::Assistant);
    auto previous=p;
    console::show_assistant("paměť","Volná paměť");
    assert(p!=previous);
    console::minimize_focused();assert(console::terminal_visible());
    assert(console::activate_window(console::Overlay::Assistant));
    console::toggle_maximize_focused();console::toggle_maximize_focused();
    console::pointer_enable();
    int jw=w>=800?640:w-32,jh=int(h)-48>=340?340:int(h)-48;
    int x=(int(w)-jw)/2,y=(int(h)-48-jh)/2;
    console::pointer_event(-2000,-2000,0);
    assert(console::pointer_event(x+16+10,y+jh-30,1)==console::AssistantVersion);
    console::pointer_event(0,0,0);
    console::close_focused();assert(!console::activate_window(console::Overlay::Assistant));
    console::toggle_start();console::select_item(7);assert(console::selected_item()==7);
    console::toggle_start();
    for(unsigned yy=0;yy<h;yy++)for(unsigned xx=w;xx<pitch;xx++)assert(p[16+yy*pitch+xx]==guard);
    for(unsigned i=0;i<16;i++){assert(p[i]==guard);assert(p[16+pitch*h+i]==guard);}
}

static void check_startup(unsigned w,unsigned h,unsigned format){
    unsigned pitch=w+8;constexpr uint32_t guard=0xDEADBEEF;
    std::vector<uint32_t> p(pitch*h+32,guard);
    enoa::Framebuffer fb{};
    fb.virt=(uint64_t)(p.data()+16);fb.width=w;fb.height=h;fb.pitch=pitch*4;fb.bpp=32;fb.format=format;
    console::init(fb);console::set_watermark(nullptr,nullptr);console::set_desktop(true);
    console::write("retained terminal");
    console::show_startup(false,0);
    assert(console::overlay()==console::Overlay::Startup&&!console::terminal_visible());
    auto first=p;
    console::show_startup(false,1);assert(p!=first);
    auto boot=p;
    console::show_startup(true,1);assert(p!=boot);
    auto welcome=p;
    console::set_status("test","RAM 2/512 MiB");
    console::animation_tick();console::draw_cursor(true);
    console::pointer_enable();assert(console::pointer_event(0,0,1)==0);
    console::toggle_start();assert(p==welcome);
    console::show_startup(true,999);auto last=p;
    console::show_startup(true,console::STARTUP_FRAMES-1);assert(p==last);
    console::show_login("test",0,false,"");
    assert(console::overlay()==console::Overlay::Login);
    console::show_startup(true,0);console::show_terminal(true);
    assert(console::terminal_visible());
    for(unsigned yy=0;yy<h;yy++)for(unsigned xx=w;xx<pitch;xx++)assert(p[16+yy*pitch+xx]==guard);
    for(unsigned i=0;i<16;i++){assert(p[i]==guard);assert(p[16+pitch*h+i]==guard);}
}

int main() {
    for (auto format : {enoa::FB_BGRX, enoa::FB_RGBX}) {
        check_mode(1280, 800, format);
        check_mode(1024, 768, format);
        check_mode(800, 600, format);
        check_mode(400, 300, format);
        check_mode(320, 200, format); // small displays fall back to the console
        check_maximize(400,300,format);
        check_maximize(1280,800,format);
        check_startup(400,300,format);
        check_startup(1280,800,format);
    }
    check_interaction(400,300);
    check_interaction(1280,800);
    check_window_composition();
    check_resize();
    check_snap();
    check_desktop_items();
    check_files_grid_and_animation();
    check_assistant(400,300);
    check_assistant(1280,800);
    std::puts("PASS: desktop restore, hidden output, scroll clipping, framebuffer bounds, RGB/BGR, pointer and Unicode previews");
}
