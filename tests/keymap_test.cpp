// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include "../kernel/drivers/keymap.h"
#include "../common/utf8.h"

static void none(keyboard::Keymap& map, uint8_t sc) {
    uint32_t out[2]; assert(map.feed(sc, out) == 0);
}
static void key(keyboard::Keymap& map, uint8_t sc, uint32_t want) {
    uint32_t out[2]; assert(map.feed(sc, out) == 1); assert(out[0] == want);
}
static void shift(keyboard::Keymap& map, bool down) { none(map, down ? 0x2A : 0xAA); }
static void altgr(keyboard::Keymap& map, bool down) { none(map, 0xE0); none(map, down ? 0x38 : 0xB8); }

int main() {
    keyboard::Keymap map;
    assert(map.layout() == keyboard::Layout::CZ);
    key(map, 0x15, 'z'); key(map, 0x2C, 'y');
    const char32_t* row = U"+ěščřžýáíé";
    for (unsigned i = 0; i < 10; i++) key(map, (uint8_t)(2+i), row[i]);
    shift(map, true);
    for (unsigned i = 0; i < 10; i++) key(map, (uint8_t)(2+i), '0' + (i+1)%10);
    key(map, 0x15, 'Z'); shift(map, false);
    altgr(map, true);
    key(map, 0x2F, '@'); key(map, 0x10, '\\'); key(map, 0x11, '|');
    key(map, 0x21, '['); key(map, 0x22, ']'); key(map, 0x30, '{'); key(map, 0x31, '}');
    key(map, 0x33, '<'); key(map, 0x34, '>'); key(map, 0x12, U'€');
    altgr(map, false);
    none(map, 0x0D); key(map, 0x12, U'é'); // acute + e
    shift(map, true); none(map, 0x0D); shift(map, false); key(map, 0x31, U'ň');
    shift(map, true); none(map, 0x0D); key(map, 0x20, U'Ď'); shift(map, false);
    none(map, 0x0D); key(map, 0x39, U'´');
    none(map, 0x0D); none(map, 0x0E); key(map, 0x1E, 'a'); // cancel composition
    none(map, 0x0D);
    uint32_t out[2]; assert(map.feed(0x10,out)==2 && out[0]==U'´' && out[1]=='q');
    none(map, 0x3A); key(map, 0x03, U'Ě'); key(map, 0x10, 'Q');
    none(map, 0x3A); key(map, 0x10, 'Q'); // autorepeat must not toggle CapsLock
    none(map, 0xBA); none(map, 0x3A); none(map, 0xBA);
    // Both Shift keys remain active until both are released.
    shift(map, true); none(map, 0x36); shift(map, false); key(map, 0x10, 'Q'); none(map, 0xB6);
    // PrintScreen's fake extended Shift and Pause's control-like bytes are ignored.
    none(map, 0xE0); none(map, 0x2A); key(map, 0x10, 'q');
    none(map, 0xE1); for (uint8_t sc : {0x1D,0x45,0xE1,0x9D,0xC5}) none(map, sc);
    key(map, 0x10, 'q');
    // Windows key: Start opens on release, combinations never open it.
    none(map, 0xE0); none(map, 0x5B); none(map, 0xE0); key(map, 0xDB, 31);
    none(map, 0xE0); none(map, 0x5B); key(map, 0x12, keyboard::KEY_WM_FILES); none(map, 0x92);
    none(map, 0xE0); key(map, 0x48, keyboard::KEY_WM_MAXIMIZE); none(map, 0xE0); none(map, 0xC8);
    key(map, 0x20, keyboard::KEY_WM_DESKTOP); none(map, 0x1E); none(map, 0xE0); none(map, 0xDB);
    key(map, 0x12, 'e');
    // Alt+Tab cycles; releasing Alt commits the switch. Alt+F4 closes.
    none(map, 0x38); key(map, 0x0F, keyboard::KEY_WM_SWITCH); key(map, 0x0F, keyboard::KEY_WM_SWITCH);
    key(map, 0xB8, keyboard::KEY_WM_SWITCH_DONE);
    none(map, 0x38); key(map, 0x3E, keyboard::KEY_WM_CLOSE); none(map, 0xB8);
    key(map, 0x3B, 31); key(map, 0x3C, 30); // F1 / F2
    none(map, 0xE0); key(map, 0x48, keyboard::KEY_UP); none(map, 0xE0); key(map, 0x50, keyboard::KEY_DOWN);
    none(map, 0xE0); key(map, 0x4B, keyboard::KEY_LEFT); none(map, 0xE0); key(map, 0x53, keyboard::KEY_DELETE);
    none(map, 0x1D); key(map, 0x2E, 3); key(map, 0x20, 4); key(map, 0x14, 20);
    none(map, 0x38); none(map, 0x16); assert(map.layout() == keyboard::Layout::US);
    none(map, 0xB8); none(map, 0x9D);
    key(map, 0x15, 'y'); key(map, 0x2C, 'z'); key(map, 0x03, '2'); key(map, 0x35, '/');
    none(map, 0x1D); none(map, 0x38); none(map, 0x2E);
    assert(map.layout()==keyboard::Layout::CZ); none(map, 0xB8); none(map, 0x9D);
    for (uint32_t rune : {uint32_t('a'),uint32_t(U'ě'),uint32_t(U'Ů'),uint32_t(U'€'),0x1F600u}) {
        char bytes[4]; unsigned count=utf8::encode(rune,bytes); utf8::Decoder decoder;
        uint32_t decoded=0;
        for (unsigned i=0;i<count;i++) assert(decoder.feed((uint8_t)bytes[i],decoded)==(i+1==count));
        assert(decoded==rune);
    }
    const char text[] = "a\xC4\x8D\xE2\x82\xAC"; // a, c-caron, euro
    assert(utf8::previous_start(text,6)==3);
    assert(utf8::previous_start(text,3)==1);
    assert(utf8::previous_start(text,1)==0);
    assert(utf8::previous_start(text,0)==0);
    utf8::Decoder invalid;
    assert(!invalid.feed(0xED,out[0])); assert(!invalid.feed(0xA0,out[0]));
    assert(invalid.feed(0x80,out[0]) && out[0]=='?'); // reject surrogate
    std::puts("PASS: CZ/US, QWERTZ, diacritics, dead keys, AltGr, shortcuts, modifiers, UTF-8");
}
