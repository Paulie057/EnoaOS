#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Generate antialiased UI glyphs. Terminal bitmap font remains unchanged."""
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
from mkfont import extra_codepoints

font = ImageFont.truetype(sys.argv[1], 14)
ascent, _ = font.getmetrics()
with Path(sys.argv[2]).open("w") as out:
    out.write("// generated UI coverage masks, 8x16 pixels per glyph\n")
    for code in [*range(384), *extra_codepoints()]:
        img = Image.new("L", (8, 16))
        if code >= 33 and not 127 <= code < 160:
            ch = chr(code)
            left, top, right, bottom = font.getbbox(ch)
            width = max(8, right-left)
            src = Image.new("L", (width, 16))
            ImageDraw.Draw(src).text(((width-(right-left))//2-left, 13-ascent),
                                    ch, fill=255, font=font)
            img = src.resize((8, 16), Image.Resampling.LANCZOS)
        out.write("{" + ",".join(str(v) for v in img.getdata()) + "},\n")
