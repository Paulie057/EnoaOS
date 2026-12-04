// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// bounce - bouncing square drawn through the FB_FILL syscall. Run it with: bg bounce
#include "lib/enoa.h"
using namespace enoa;

int main() {
    uint32_t fb[2];
    fb_info(fb);
    const int S = 40, AW = 360, AH = 220;                 // arena in the top-right corner
    const int AX = (int)fb[0] - AW - 16, AY = 40;
    static const uint32_t colors[] = {0xFFB86C, 0xFF6AC1, 0x57C7FF, 0x5AF78E, 0xF3F99D};
    int x = 10, y = 10, dx = 4, dy = 3, ci = 0;

    fb_fill(AX - 2, AY - 2, AW + 4, AH + 4, 0x2A2F3A);
    fb_fill(AX, AY, AW, AH, 0x0B0E14);
    for (int frame = 0; frame < 20 * 60; frame++) {        // ~60 s
        fb_fill(AX + x, AY + y, S, S, 0x0B0E14);
        x += dx; y += dy;
        if (x <= 0 || x + S >= AW) { dx = -dx; x += dx; ci = (ci + 1) % 5; }
        if (y <= 0 || y + S >= AH) { dy = -dy; y += dy; ci = (ci + 1) % 5; }
        fb_fill(AX + x, AY + y, S, S, colors[ci]);
        sleep_ms(50);
    }
    fb_fill(AX - 2, AY - 2, AW + 4, AH + 4, 0x10131A);
    return 0;
}
