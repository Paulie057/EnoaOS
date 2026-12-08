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
    unsigned pause_bytes_ = 0;
    uint32_t dead_ = 0;
};
}
