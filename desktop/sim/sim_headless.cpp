// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
//
// Headless run of the desktop simulator: drives the same session as the
// Windows simulator through a fixed scenario (keyboard scan codes and mouse
// clicks) and writes PPM screenshots. Used by `make desktop-sim-test`.
//
//   sim_headless OUT_DIR [width height]
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>
#include "session.h"

namespace {
unsigned W = 1280, H = 800;
std::vector<uint32_t> pixels;
std::string out_dir;
int frame = 0;

void shot(const char* name) {
    char path[512];
    std::snprintf(path, sizeof path, "%s/%02d-%s.ppm", out_dir.c_str(), ++frame, name);
    FILE* f = std::fopen(path, "wb");
    std::fprintf(f, "P6\n%u %u\n255\n", W, H);
    for (uint32_t p : pixels) { unsigned char c[3] = {uint8_t(p >> 16), uint8_t(p >> 8), uint8_t(p)}; std::fwrite(c, 1, 3, f); }
    std::fclose(f);
}

struct Driver {
    sim::Session& s;
    void scan(unsigned code, bool ext = false) {          // press and release
        uint32_t out[2];
        for (bool release : {false, true}) {
            if (ext) s.keymap().feed(0xE0, out);
            unsigned n = s.keymap().feed(uint8_t(code | (release ? 0x80 : 0)), out);
            for (unsigned i = 0; i < n; i++) s.key(out[i]);
        }
    }
    void hold(unsigned code, bool ext, bool release) {
        uint32_t out[2];
        if (ext) s.keymap().feed(0xE0, out);
        unsigned n = s.keymap().feed(uint8_t(code | (release ? 0x80 : 0)), out);
        for (unsigned i = 0; i < n; i++) s.key(out[i]);
    }
    void click(int x, int y, uint8_t b = 1) {
        s.pointer(-4000, -4000, 0); s.pointer(x, y, 0);
        s.pointer(0, 0, b); s.pointer(0, 0, 0);
    }
    void type(const char* text) {                          // US scan codes for a-z, space, Enter
        static const char* rows[] = {"qwertyuiop", "asdfghjkl", "zxcvbnm"};
        static const unsigned base[] = {0x10, 0x1E, 0x2C};
        for (const char* p = text; *p; p++) {
            if (*p == ' ') { scan(0x39); continue; }
            if (*p == '\n') { scan(0x1C); continue; }
            for (int r = 0; r < 3; r++) for (int i = 0; rows[r][i]; i++) if (rows[r][i] == *p) scan(base[r] + i);
        }
    }
};
}

int main(int argc, char** argv) {
    out_dir = argc > 1 ? argv[1] : ".";
    if (argc > 3) { W = unsigned(std::atoi(argv[2])); H = unsigned(std::atoi(argv[3])); }
    std::filesystem::create_directories(out_dir);
    pixels.assign(size_t(W) * H, 0);
    enoa::Framebuffer fb{};
    fb.virt = uint64_t(pixels.data()); fb.width = W; fb.height = H; fb.pitch = W * 4; fb.bpp = 32; fb.format = enoa::FB_BGRX;
    console::init(fb);
    sim::Session s(std::filesystem::path(out_dir) / "enoa-root");
    s.keymap().set_layout(keyboard::Layout::US);
    console::set_input_layout(false);
    Driver d{s};
    s.begin();
    s.tick(0);
    d.type("ls\n");
    shot("terminal");
    assert(console::terminal_visible());

    d.hold(0x5B, true, false); d.hold(0x5B, true, true);      // Win alone: Start
    for (int i = 0; i < 6; i++) s.tick(0);
    assert(console::overlay() == console::Overlay::Start);
    shot("start");
    d.scan(0x01);                                               // Esc closes Start
    assert(console::overlay() != console::Overlay::Start);

    d.hold(0x5B, true, false); d.scan(0x12); d.hold(0x5B, true, true);   // Win+E: Files
    assert(console::overlay() == console::Overlay::Files);
    shot("files-home");
    d.scan(0x1D); d.click(0, 0);                                // (harmless)
    s.input(1);                                                 // Ctrl+A quick folder: Desktop
    assert(console::overlay() == console::Overlay::Files);
    s.input('\n');                                              // open Vitejte.txt
    shot("files-preview");

    d.hold(0x5B, true, false); d.scan(0x4B, true); d.hold(0x5B, true, true);   // Win+Left
    d.hold(0x38, false, false); d.scan(0x0F);                   // Alt+Tab
    shot("switcher");
    d.hold(0x38, false, true);
    assert(console::terminal_visible());
    d.hold(0x5B, true, false); d.scan(0x4D, true); d.hold(0x5B, true, true);   // Win+Right
    shot("snapped");

    d.click(int(W) - 3, int(H) - 24);                           // show desktop
    assert(console::overlay() == console::Overlay::None && !console::terminal_visible());
    shot("desktop");
    d.click(26, int(H) - 24);                                   // Start button
    assert(console::overlay() == console::Overlay::Start);
    console::select_item(3);
    s.input('\n');                                              // Vypnout
    assert(s.quit());
    std::printf("PASS: desktop simulator scenario, %d screenshots in %s\n", frame, out_dir.c_str());
}
