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
        assert(max.x==0 && max.y==0 && max.w==w && max.h==h-TASKBAR_H);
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
        Rect start=fit({16,48,w/2,h/2},area);
        assert(resize_edges(start,start.x+start.w-1,start.y+start.h-1)==(Right|Bottom));
        assert(resize_edges(start,start.x+start.w/2,start.y+8)==0);
        auto large=resized(start,area,Right|Bottom,10000,10000,240,96);
        assert(large.x==start.x && large.y==start.y);
        assert(large.x+large.w==area.x+area.w && large.y+large.h==area.y+area.h);
        auto small=resized(start,area,Right|Bottom,-10000,-10000,240,96);
        assert(small.w==240 && small.h==96);
        auto horizontal=resized(start,area,Right,40,40,240,96);
        assert(horizontal.h==start.h && horizontal.y==start.y);
        auto vertical=resized(start,area,Bottom,40,40,240,96);
        assert(vertical.w==start.w && vertical.x==start.x);
        // A window can be snapped only to a zone large enough for its content.
        assert(snap_target(area,w/2,0,368,196)==Snap::Top);
        assert(snap_target(area,w/2,h-1,368,196)==Snap::None);
        auto left_target=snap_target(area,0,h/2,368,196);
        auto right_target=snap_target(area,w-1,h/2,368,196);
        assert(left_target==(w/2>=368?Snap::Left:Snap::None));
        assert(right_target==(w/2>=368?Snap::Right:Snap::None));
        Rect left_box=snap_box(area,Snap::Left),right_box=snap_box(area,Snap::Right);
        assert(left_box.x==area.x && left_box.x+left_box.w==right_box.x);
        assert(right_box.x+right_box.w==area.x+area.w && right_box.h==area.h);
        p.reset(start,area);
        p.snap(Snap::Left);
        assert(p.arranged() && !p.maximized);
        p.move(100,100,area);
        assert(p.box(area).x==left_box.x && p.box(area).w==left_box.w);
        p.toggle();
        assert(!p.arranged() && p.box(area).x==start.x && p.box(area).w==start.w);
        p.snap(Snap::Top);
        assert(p.maximized && p.box(area).w==area.w);
        p.toggle();
        assert(!p.arranged() && p.box(area).h==start.h);
    }
    std::puts("PASS: window geometry, work area, drag bounds, resize, snap and maximize/restore");
}
