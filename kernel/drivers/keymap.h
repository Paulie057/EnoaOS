// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

namespace keyboard {
enum class Layout { CZ, US };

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
