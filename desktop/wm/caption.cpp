// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Title bars: caption buttons and window hit tests.
#include "../internal.h"

namespace desk {

int title_hover=-1;
                              // window*4 + button (0 close, 1 max, 2 min)
Window title_click_window=Window::None;
          // double-click detection on title bars
uint64_t title_click_ms;
int title_click_x,title_click_y;
Window peek_saved[wm::CAPACITY];
unsigned peek_count;
void title_controls(unsigned x,unsigned y,unsigned w,Window id) {
    bool focused=windows.focused()==id && active_overlay!=Overlay::Start;
    const bool light=id!=Window::Terminal;
    const unsigned glyph=light?(focused?0x1D3A52:0x6E8496):(focused?0xDCE8F2:0x8296A8);
    for(int b=0;b<3;b++){
        const int bx=int(x+w)-CAPTION_W*(b+1);
        const bool hot=title_hover==int(id)*4+b;
        unsigned ink=glyph;
        if(hot){
            if(b==0){round_rect(bx+3,y+3,CAPTION_W-6,TITLE_H-6,6,0xC42B1C);ink=0xFFFFFF;}
            else round_rect(bx+3,y+3,CAPTION_W-6,TITLE_H-6,6,light?0x7FA7C8:0x8FB4D6,light?70:60);
        }
        const int gx=bx+(CAPTION_W-10)/2,gy=int(y)+(int(TITLE_H)-10)/2;
        if(b==2) console::fill_rect(gx,gy+5,10,1,ink);
        else if(b==1){
            auto outline=[&](int xx,int yy){
                console::fill_rect(xx,yy,10,1,ink);console::fill_rect(xx,yy+9,10,1,ink);
                console::fill_rect(xx,yy,1,10,ink);console::fill_rect(xx+9,yy,1,10,ink);
            };
            if(placements[unsigned(id)].arranged()){
                console::fill_rect(gx+2,gy-2,9,1,ink);console::fill_rect(gx+10,gy-2,1,9,ink);
                outline(gx-1,gy+1);
            }else outline(gx,gy);
        }else for(int i=0;i<10;i++){
            console::fill_rect(gx+i,gy+i,1,1,ink);
            console::fill_rect(gx+9-i,gy+i,1,1,ink);
        }
    }
}
Window window_at(int x,int y) {
    for(unsigned i=windows.count();i>0;i--)
        if(window_box(windows.at(i-1)).contains(x,y)) return windows.at(i-1);
    return Window::None;
}
// Caption button under the pointer: window*4 + 0 close, 1 maximize, 2 minimize.
int title_button_at(int x,int y){
    Window id=window_at(x,y);
    if(id==Window::None)return -1;
    auto b=window_box(id);
    int xx=x-b.x,yy=y-b.y;
    if(yy<1||yy>=int(TITLE_H)||xx<b.w-CAPTION_W*3)return -1;
    return int(id)*4+(b.w-1-xx)/CAPTION_W;
}

} // namespace desk
