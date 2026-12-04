// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// mandel - Mandelbrot set with doubles (SSE), drawn via FB_FILL. Proves FPU state survives preemption.
#include "lib/enoa.h"
using namespace enoa;

static uint32_t palette(int it, int max) {
    if (it >= max) return 0x000000;
    double t = (double)it / max;
    int r = (int)(9 * (1 - t) * t * t * t * 255);
    int g = (int)(15 * (1 - t) * (1 - t) * t * t * 255);
    int b = (int)(8.5 * (1 - t) * (1 - t) * (1 - t) * t * 255);
    return (uint32_t)((r << 16) | (g << 8) | b);
}

int main() {
    uint32_t fb[2]; fb_info(fb);
    const int W = 420, H = 280, X0 = (int)fb[0] - W - 16, Y0 = 290, MAXIT = 96;
    uint64_t start = uptime_ms();
    for (int py = 0; py < H; py++) {
        for (int px = 0; px < W; px++) {
            double cr = -2.2 + 3.2 * px / W, ci = -1.2 + 2.4 * py / H;
            double zr = 0, zi = 0;
            int it = 0;
            while (it < MAXIT && zr * zr + zi * zi < 4.0) {
                double t = zr * zr - zi * zi + cr;
                zi = 2 * zr * zi + ci;
                zr = t;
                it++;
            }
            fb_fill(X0 + px, Y0 + py, 1, 1, palette(it, MAXIT));
        }
    }
    printf("[mandel %d] %dx%d px za %lu ms\n", getpid(), W, H, uptime_ms() - start);
    return 0;
}
