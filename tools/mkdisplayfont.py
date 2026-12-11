#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Generate a proportional antialiased UI atlas; terminal cells stay unchanged."""
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
from mkfont import extra_codepoints

size = int(sys.argv[3]) if len(sys.argv) > 3 else 21
if not 12 <= size <= 21:
    raise SystemExit("font size must be 12..21")
font = ImageFont.truetype(sys.argv[1], size)
ascent, _ = font.getmetrics()
with Path(sys.argv[2]).open("w") as out:
    out.write("// generated proportional title coverage, 24x26 per glyph\n")
    for code in [*range(384), *extra_codepoints()]:
        img = Image.new("L", (24, 26))
        ch = chr(code) if code >= 32 and not 127 <= code < 160 else " "
        left, _, right, _ = font.getbbox(ch)
        origin = max(0, -left)
        advance = max(1, min(24, int(font.getlength(ch) + 0.5) + origin))
        if ch != " ":
            ImageDraw.Draw(img).text((origin, size-ascent), ch, fill=255, font=font)
        out.write("{" + str(advance) + ",{" + ",".join(str(v) for v in img.getdata()) + "}},\n")
