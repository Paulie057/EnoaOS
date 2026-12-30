// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Task Manager window.
#include "../internal.h"

namespace desk {

void paint_tasks(){
    auto b=window_box(Window::Tasks);
    constexpr unsigned bg=0xE9F3FB,header=0xBFD9EE,card=0xF9FCFF,ink=0x183A56,muted=0x4C6881;
    shadow(b.x,b.y,b.w,b.h);round_rect(b.x,b.y,b.w,b.h,12,bg);
    console::fill_rect(b.x,b.y,b.w,32,header);
    app_icon(b.x+10,b.y+4,9,24);text(b.x+42,b.y+8,"Správce úloh",ink,header);
    title_controls(b.x,b.y,b.w,Window::Tasks);
    bool wide=b.w>=560&&b.h>=260;
    int cw=(b.w-40)/2;
    for(int i=0;i<2;i++){
        int x=b.x+16+i*(cw+8);
        round_rect(x,b.y+44,cw,wide?68:48,8,card);
        text(x+10,b.y+51,i?"RAM":"CPU",muted,card);
        const char* value=i?task_snapshot.memory:task_snapshot.cpu;
        assistant_text(x+10,b.y+69,cw-20,1,value[0]?value:"--",ink,card);
        if(wide){
            unsigned pct=i?(task_snapshot.ram_total?unsigned(task_snapshot.ram_used*100/task_snapshot.ram_total):0):task_snapshot.cpu_percent;
            if(pct>100)pct=100;
            round_rect(x+10,b.y+96,cw-20,6,3,0xD5E6F3);
            if(pct)round_rect(x+10,b.y+96,(cw-20)*pct/100,6,3,i?0x4CA49B:0x428BD0);
        }
    }
    int top=b.y+(wide?124:102);
    text(b.x+16,top,"Vlákna systému",ink,bg);
    top+=20;
    round_rect(b.x+12,top,b.w-24,24,5,header);
    text(b.x+20,top+4,"TID",muted,header);
    text(b.x+76,top+4,"Název",muted,header);
    if(wide){text(b.x+b.w-304,top+4,"Stav",muted,header);text(b.x+b.w-192,top+4,"Typ",muted,header);text(b.x+b.w-104,top+4,"CPU ms",muted,header);}
    else text(b.x+b.w-104,top+4,"Stav",muted,header);
    top+=28;
    unsigned count=task_snapshot.count;
    for(unsigned i=0;i<count&&top+22<b.y+b.h-24;i++,top+=24){
        auto& row=task_snapshot.rows[i];unsigned fill=i%2?bg:card;
        round_rect(b.x+12,top,b.w-24,22,4,fill);
        assistant_text(b.x+20,top+3,48,1,row.id,ink,fill);
        assistant_text(b.x+76,top+3,wide?b.w-388:b.w-188,1,row.name,ink,fill);
        assistant_text(b.x+b.w-(wide?304:104),top+3,88,1,row.state,muted,fill);
        if(wide){text(b.x+b.w-192,top+3,row.kernel?"Jádro":"User",muted,fill);assistant_text(b.x+b.w-104,top+3,88,1,row.cpu_ms,ink,fill);}
    }
    text(b.x+16,b.y+b.h-22,"Živý přehled | Esc",muted,bg);
}

} // namespace desk

namespace console {
using namespace desk;

void show_tasks(){
    if(!desktop||modal())return;
    open_window(Window::Tasks);repaint();
}
void set_tasks(const TaskSnapshot& snapshot){
    task_snapshot=snapshot;
    if(task_snapshot.count>TASK_ROWS_MAX)task_snapshot.count=TASK_ROWS_MAX;
}

} // namespace console
