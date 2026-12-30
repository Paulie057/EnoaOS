// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "keymap.h"

namespace {
constexpr uint32_t ACUTE = 0x110000, CARON = 0x110001, RING = 0x110002, UMLAUT = 0x110003;
const uint32_t US[128] = {
    0,27,'1','2','3','4','5','6','7','8','9','0','-','=','\b',
    '\t','q','w','e','r','t','y','u','i','o','p','[',']','\n',
    0,'a','s','d','f','g','h','j','k','l',';','\'','`',
    0,'\\','z','x','c','v','b','n','m',',','.','/',0,'*',0,' '
};
const uint32_t US_SHIFT[128] = {
    0,27,'!','@','#','$','%','^','&','*','(',')','_','+','\b',
    '\t','Q','W','E','R','T','Y','U','I','O','P','{','}','\n',
    0,'A','S','D','F','G','H','J','K','L',':','"','~',
    0,'|','Z','X','C','V','B','N','M','<','>','?',0,'*',0,' '
};
const uint32_t CZ[128] = {
    0,27,'+',U'ě',U'š',U'č',U'ř',U'ž',U'ý',U'á',U'í',U'é','=',ACUTE,'\b',
    '\t','q','w','e','r','t','z','u','i','o','p',U'ú',')','\n',
    0,'a','s','d','f','g','h','j','k','l',U'ů',U'§',';',
    0,UMLAUT,'y','x','c','v','b','n','m',',','.','-',0,'*',0,' '
};
const uint32_t CZ_SHIFT[128] = {
    0,27,'1','2','3','4','5','6','7','8','9','0','%',CARON,'\b',
    '\t','Q','W','E','R','T','Z','U','I','O','P','/','(','\n',
    0,'A','S','D','F','G','H','J','K','L','"','!',RING,
    0,'\'','Y','X','C','V','B','N','M','?',':','_',0,'*',0,' '
};

uint32_t upper(uint32_t c) {
    if (c >= 'a' && c <= 'z') return c - 32;
    const char32_t* lower = U"áčďéěíňóřšťúůýžäöü";
    const char32_t* caps = U"ÁČĎÉĚÍŇÓŘŠŤÚŮÝŽÄÖÜ";
    for (unsigned i = 0; lower[i]; i++) if (c == lower[i]) return caps[i];
    return c;
}

uint32_t spacing(uint32_t accent) {
    switch (accent) {
    case ACUTE: return U'´'; case CARON: return U'ˇ';
    case RING: return U'°'; case UMLAUT: return U'¨';
    }
    return 0;
}

uint32_t compose(uint32_t accent, uint32_t c) {
    if (accent == RING) { if (c == 'u') return U'ů'; if (c == 'U') return U'Ů'; return 0; }
    if (accent == UMLAUT) {
        if (c == 'a') return U'ä'; if (c == 'A') return U'Ä';
        if (c == 'o') return U'ö'; if (c == 'O') return U'Ö';
        if (c == 'u') return U'ü'; if (c == 'U') return U'Ü';
        return 0;
    }
    struct Pair { uint32_t base, acute, caron; };
    const Pair pairs[] = {
        {'a',U'á',0}, {'c',U'ć',U'č'}, {'d',0,U'ď'}, {'e',U'é',U'ě'},
        {'i',U'í',0}, {'n',U'ń',U'ň'}, {'o',U'ó',0}, {'r',U'ŕ',U'ř'},
        {'s',U'ś',U'š'}, {'t',0,U'ť'}, {'u',U'ú',0}, {'y',U'ý',0}, {'z',U'ź',U'ž'},
    };
    for (auto& pair : pairs) if (pair.base == c || upper(pair.base) == c) {
        uint32_t result = accent == ACUTE ? pair.acute : pair.caron;
        return c == pair.base ? result : upper(result);
    }
    return 0;
}

uint32_t altgr(uint8_t code) {
    switch (code) {
    case 0x02: return '!'; case 0x03: return '@'; case 0x04: return '#';
    case 0x05: return '$'; case 0x06: return '%'; case 0x07: return '^';
    case 0x08: return '&'; case 0x09: return '*'; case 0x0A: return '{'; case 0x0B: return '}';
    case 0x10: return '\\'; case 0x11: return '|'; case 0x12: return U'€';
    case 0x1A: case 0x21: return '['; case 0x1B: case 0x22: return ']';
    case 0x1E: return '~'; case 0x23: return '`'; case 0x24: return '\'';
    case 0x27: return '$'; case 0x28: return '\''; case 0x29: return '`';
    case 0x2B: return '\\'; case 0x2C: return U'°'; case 0x2D: return '#';
    case 0x2E: return '&'; case 0x2F: return '@'; case 0x30: return '{';
    case 0x31: return '}'; case 0x32: return '^'; case 0x33: return '<';
    case 0x34: return '>'; case 0x35: return '*'; case 0x56: return '/';
    }
    return 0;
}
}

namespace keyboard {
unsigned Keymap::feed(uint8_t sc, uint32_t out[2]) {
    if (pause_bytes_) { pause_bytes_--; return 0; }
    if (sc == 0xE1) { pause_bytes_ = 5; return 0; }
    if (sc == 0xE0) { extended_ = true; return 0; }
    bool ext = extended_; extended_ = false;
    bool release = sc & 0x80;
    uint8_t code = sc & 0x7F;
    if (!ext && code == 0x2A) { left_shift_ = !release; return 0; }
    if (!ext && code == 0x36) { right_shift_ = !release; return 0; }
    if (code == 0x1D) { (ext ? right_ctrl_ : left_ctrl_) = !release; return 0; }
    if (ext && code == 0x38) { altgr_ = !release; return 0; }
    if (!ext && code == 0x38) {
        left_alt_ = !release;
        if (release && switching_) { switching_ = false; out[0] = KEY_WM_SWITCH_DONE; return 1; }
        return 0;
    }
    // Windows key: alone it opens Start when released; held, it starts a shortcut.
    if (ext && (code == 0x5B || code == 0x5C)) {
        if (!release) { if (!gui_) gui_combo_ = false; gui_ = true; return 0; }
        gui_ = false;
        if (!gui_combo_) { out[0] = 31; return 1; }
        return 0;
    }
    if (!ext && code == 0x3A) {
        if (!release && !caps_down_) caps_ = !caps_;
        caps_down_ = !release;
        return 0;
    }
    if (release) return 0;
    if (gui_) {
        gui_combo_ = true;
        uint32_t wm = 0;
        if (ext) switch (code) {
            case 0x48: wm = KEY_WM_MAXIMIZE; break;   case 0x50: wm = KEY_WM_RESTORE; break;
            case 0x4B: wm = KEY_WM_SNAP_LEFT; break;  case 0x4D: wm = KEY_WM_SNAP_RIGHT; break;
        } else switch (code) {
            case 0x20: case 0x32: wm = KEY_WM_DESKTOP; break;   // D, M
            case 0x12: wm = KEY_WM_FILES; break;                // E
        }
        if (wm) { out[0] = wm; return 1; }
        return 0;                                               // other Win combinations are reserved
    }
    if (left_alt_ && !altgr_ && !(left_ctrl_ || right_ctrl_) && !ext) {
        if (code == 0x0F) { switching_ = true; out[0] = (left_shift_ || right_shift_) ? KEY_WM_SWITCH_BACK : KEY_WM_SWITCH; return 1; }
        if (code == 0x3E) { out[0] = KEY_WM_CLOSE; return 1; }
    }
    // Available during login too; choosing a layout does not depend on the
    // current mapping or require entering a command with the wrong layout.
    if (!ext && left_alt_ && (left_ctrl_ || right_ctrl_)) {
        if (code == 0x16) { set_layout(Layout::US); return 0; } // Ctrl+Alt+U
        if (code == 0x2E) { set_layout(Layout::CZ); return 0; } // Ctrl+Alt+C
    }
    uint32_t c = 0;
    bool shift = left_shift_ || right_shift_;
    if (ext) {
        if (code == 0x1C) c = '\n'; // keypad Enter
        if (code == 0x35) c = '/';
        switch (code) {
        case 0x48: c = KEY_UP; break;       case 0x50: c = KEY_DOWN; break;
        case 0x4B: c = KEY_LEFT; break;     case 0x4D: c = KEY_RIGHT; break;
        case 0x47: c = KEY_HOME; break;     case 0x4F: c = KEY_END; break;
        case 0x49: c = KEY_PAGE_UP; break;  case 0x51: c = KEY_PAGE_DOWN; break;
        case 0x52: c = KEY_INSERT; break;   case 0x53: c = KEY_DELETE; break;
        }
        if (c >= KEY_UP) { out[0] = c; return 1; }   // no Caps Lock, Ctrl or dead keys for these
    } else if (layout_ == Layout::CZ) {
        c = altgr_ ? altgr(code) : (shift ? CZ_SHIFT[code] : CZ[code]);
        if (code == 0x56 && !altgr_) c = shift ? '|' : '\\';
    } else {
        c = shift ? US_SHIFT[code] : US[code];
        if (code == 0x56) c = shift ? '>' : '<';
    }
    if (!ext && code == 0x3B) c = 31; // F1: Start
    if (!ext && code == 0x3D) c = 28;
    if (!ext && code == 0x3C) c = 30; // F2: Settings
    if (!c) return 0;
    if (caps_) {
        // CapsLock affects letters, including accented top-row letters; Shift
        // reverses letter case, but still selects digits on the Czech top row.
        if (c >= 'A' && c <= 'Z') c += 32;
        else c = upper(c);
    }
    if (!altgr_ && (left_ctrl_ || right_ctrl_)) {
        uint32_t letter = upper(c);
        dead_ = 0;
        if (letter >= 'A' && letter <= 'Z') { out[0] = letter - 'A' + 1; return 1; }
    }
    if (c >= ACUTE) {
        if (dead_ == c) { out[0] = spacing(c); dead_ = 0; return 1; }
        if (dead_) { out[0] = spacing(dead_); dead_ = c; return 1; }
        dead_ = c; return 0;
    }
    if (dead_) {
        uint32_t accent = dead_; dead_ = 0;
        if (c == '\b' || c == 27) return 0;
        if (c == ' ') { out[0] = spacing(accent); return 1; }
        if (uint32_t combined = compose(accent, c)) { out[0] = combined; return 1; }
        if (c >= 32) { out[0] = spacing(accent); out[1] = c; return 2; }
    }
    out[0] = c; return 1;
}
}
