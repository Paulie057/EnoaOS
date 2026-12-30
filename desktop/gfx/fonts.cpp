// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Bitmap and proportional fonts (generated from DejaVu at build time).
#include "../internal.h"

namespace desk {

const uint8_t FONT[utf8::FONT_GLYPHS][16] = {
#include "font8x16.inc"
};
const uint8_t UI_FONT[utf8::FONT_GLYPHS][128] = {
#include "ui-font.inc"
};
const DisplayGlyph DISPLAY_FONT[utf8::FONT_GLYPHS] = {
#include "display-font.inc"
};
const DisplayGlyph BODY_FONT[utf8::FONT_GLYPHS] = {
#include "body-font.inc"
};

} // namespace desk
