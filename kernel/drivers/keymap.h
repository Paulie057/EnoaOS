// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

namespace keyboard {
enum class Layout { CZ, US };

// Navigation keys, as Unicode private-use codepoints (the values macOS uses).
// keyboard.cpp turns them into VT100 sequences for programs.
enum : uint32_t {
    KEY_UP = 0xF700, KEY_DOWN = 0xF701, KEY_LEFT = 0xF702, KEY_RIGHT = 0xF703,
    KEY_INSERT = 0xF727, KEY_DELETE = 0xF728, KEY_HOME = 0xF729, KEY_END = 0xF72B,
    KEY_PAGE_UP = 0xF72C, KEY_PAGE_DOWN = 0xF72D,
};

// Window-manager shortcuts (Windows key and Alt combinations). keyboard.cpp hands
// them to the desktop instead of queueing them as text.
enum : uint32_t {
    KEY_WM_FIRST = 0xF740,
    KEY_WM_DESKTOP = 0xF740,      // Win+D, Win+M
    KEY_WM_FILES,                 // Win+E
    KEY_WM_MAXIMIZE,              // Win+Up
    KEY_WM_RESTORE,               // Win+Down (restore, then minimize)
    KEY_WM_SNAP_LEFT,             // Win+Left
    KEY_WM_SNAP_RIGHT,            // Win+Right
    KEY_WM_SWITCH,                // Alt+Tab
    KEY_WM_SWITCH_BACK,           // Alt+Shift+Tab
    KEY_WM_SWITCH_DONE,           // Alt released after switching
    KEY_WM_CLOSE,                 // Alt+F4
    KEY_WM_LAST = KEY_WM_CLOSE,
};
constexpr bool is_wm_key(uint32_t c) { return c >= KEY_WM_FIRST && c <= KEY_WM_LAST; }

// Hardware-independent PS/2 set-1 decoder. One key produces up to two Unicode
// codepoints (an uncomposable dead accent followed by the typed character).
class Keymap {
public:
    void set_layout(Layout value) { layout_ = value; dead_ = 0; }
    Layout layout() const { return layout_; }
    unsigned feed(uint8_t scancode, uint32_t out[2]);
private:
    Layout layout_ = Layout::CZ;
    bool left_shift_ = false, right_shift_ = false;
    bool left_ctrl_ = false, right_ctrl_ = false, left_alt_ = false, altgr_ = false;
    bool caps_ = false, caps_down_ = false, extended_ = false;
    bool gui_ = false, gui_combo_ = false, switching_ = false;
    unsigned pause_bytes_ = 0;
    uint32_t dead_ = 0;
};
}
