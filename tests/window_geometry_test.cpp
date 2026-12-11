// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../kernel/drivers/window_geometry.h"
#include <cassert>
#include <cstdio>

int main() {
    using namespace wm;
    for(int w=400;w<=1920;w+=40)for(int h=300;h<=1200;h+=30) {
        const auto area=work_area(w,h);
        Placement p;
        p.reset({64,64,w-128,h-200},area);
        const auto original=p.box(area);
        p.toggle();
        auto max=p.box(area);
        assert(max.x==0 && max.y==32 && max.w==w && max.h==h-104);
        p.move(100,100,area);
        p.toggle();
        auto restored=p.box(area);
        assert(restored.x==original.x && restored.y==original.y);
        assert(restored.w==original.w && restored.h==original.h);
        p.move(-1000,-1000,area);
        auto left=p.box(area);
        assert(left.x==area.x && left.y==area.y);
        p.move(10000,10000,area);
        auto right=p.box(area);
        assert(right.x+right.w==area.x+area.w && right.y+right.h==area.y+area.h);
        p.reset({-100,-100,w+500,h+500},area);
        auto fitted=p.box(area);
        assert(fitted.x==area.x && fitted.y==area.y && fitted.w==area.w && fitted.h==area.h);
        assert(fitted.contains(area.x,area.y));
        assert(!fitted.contains(area.x+area.w,area.y));
        assert(!fitted.contains(area.x,area.y+area.h));
    }
    std::puts("PASS: window geometry, work area, drag bounds and maximize/restore");
}
