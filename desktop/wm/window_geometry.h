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
// Windows-style shell: no top bar, one taskbar along the bottom edge.
constexpr int TASKBAR_H = 48;
constexpr Rect work_area(int width,int height) {
    return {0,0,width,height>TASKBAR_H?height-TASKBAR_H:0};
}
constexpr Rect fit(Rect r,Rect area) {
    r.w=clamp(r.w,0,area.w);
    r.h=clamp(r.h,0,area.h);
    r.x=clamp(r.x,area.x,area.x+area.w-r.w);
    r.y=clamp(r.y,area.y,area.y+area.h-r.h);
    return r;
}

// Resize right/bottom edges from an immutable drag-start rectangle.
// Minimums are reduced only when the current screen cannot fit them.
enum Edge : unsigned { Right=1, Bottom=2 };
constexpr unsigned resize_edges(Rect r,int x,int y,int grip=7) {
    if(!r.contains(x,y))return 0;
    unsigned edges=0;
    if(x>=r.x+r.w-grip && y>=r.y+32)edges|=Right;
    if(y>=r.y+r.h-grip)edges|=Bottom;
    return edges;
}
constexpr Rect resized(Rect original,Rect area,unsigned edges,int dx,int dy,int min_w,int min_h) {
    int max_w=area.x+area.w-original.x, max_h=area.y+area.h-original.y;
    if(min_w>max_w)min_w=max_w;
    if(min_h>max_h)min_h=max_h;
    if(edges&Right)original.w=clamp(original.w+dx,min_w,max_w);
    if(edges&Bottom)original.h=clamp(original.h+dy,min_h,max_h);
    return fit(original,area);
}

// Snap is deliberately unavailable when a half-width workspace cannot fit
// the application. Top-edge maximize takes priority over corner snapping.
enum class Snap { None, Left, Right, Top };
constexpr Rect snap_box(Rect area,Snap zone) {
    if(zone==Snap::Left)return {area.x,area.y,area.w/2,area.h};
    if(zone==Snap::Right)return {area.x+area.w/2,area.y,area.w-area.w/2,area.h};
    return area;
}
constexpr Snap snap_target(Rect area,int x,int y,int min_w,int min_h,int grip=12) {
    if(area.w<min_w || area.h<min_h)return Snap::None;
    if(y<=area.y+grip)return Snap::Top;
    if(y>=area.y+area.h || area.w/2<min_w)return Snap::None;
    if(x<=area.x+grip)return Snap::Left;
    if(x>=area.x+area.w-1-grip)return Snap::Right;
    return Snap::None;
}

// The normal rectangle is retained across maximize, minimize and restore.
struct Placement {
    Rect normal{};
    bool maximized=false;
    Snap snapped=Snap::None;
    bool arranged() const { return maximized || snapped!=Snap::None; }
    void reset(Rect r,Rect area) { normal=fit(r,area); maximized=false;snapped=Snap::None; }
    Rect box(Rect area) const { return maximized?area:snapped!=Snap::None?snap_box(area,snapped):fit(normal,area); }
    void toggle() {
        if(arranged()){maximized=false;snapped=Snap::None;}
        else maximized=true;
    }
    void snap(Snap zone) { maximized=zone==Snap::Top;snapped=maximized?Snap::None:zone; }
    void move(int x,int y,Rect area) {
        if(arranged())return;
        normal.x=x;normal.y=y;normal=fit(normal,area);
    }
};
}
