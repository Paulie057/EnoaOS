// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once

namespace wm {
struct Rect {
    int x,y,w,h;
    constexpr bool contains(int px,int py) const {
        return px>=x && py>=y && px<x+w && py<y+h;
    }
};
constexpr int clamp(int value,int lo,int hi) {
    return value<lo?lo:value>hi?hi:value;
}
constexpr Rect work_area(int width,int height) {
    return {0,32,width,height>104?height-104:0};
}
constexpr Rect fit(Rect r,Rect area) {
    r.w=clamp(r.w,0,area.w);
    r.h=clamp(r.h,0,area.h);
    r.x=clamp(r.x,area.x,area.x+area.w-r.w);
    r.y=clamp(r.y,area.y,area.y+area.h-r.h);
    return r;
}

// The normal rectangle is retained across maximize, minimize and restore.
struct Placement {
    Rect normal{};
    bool maximized=false;
    void reset(Rect r,Rect area) { normal=fit(r,area); maximized=false; }
    Rect box(Rect area) const { return maximized?area:fit(normal,area); }
    void toggle() { maximized=!maximized; }
    void move(int x,int y,Rect area) {
        if(maximized)return;
        normal.x=x;normal.y=y;normal=fit(normal,area);
    }
};
}
