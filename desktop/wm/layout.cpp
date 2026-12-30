// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Window placement and layout of the terminal grid.
#include "../internal.h"

namespace desk {

// Change terminal dimensions without writing beyond the fixed cell backing store.
// Keep the cursor visible and the overlapping cells; no text reflow/scrollback yet.
void terminal_geometry(bool preserve) {
    auto box=window_box(Window::Terminal);
    win_x=box.x;win_y=box.y;win_w=box.w;win_h=box.h;
    view_x=win_x+8;
    view_y=win_y+TITLE_H+8-CH;
    unsigned cols=(win_w-16)/CW,rows=(win_h-TITLE_H-16)/CH+1;
    if(cols>MAX_COLS)cols=MAX_COLS;
    if(rows>MAX_ROWS)rows=MAX_ROWS;
    if(!cols)cols=1;
    if(rows<2)rows=2;
    if(preserve && (cols!=ncols || rows!=nrows)) {
        unsigned shift=cy>=rows?cy-(rows-1):0;
        unsigned keep_rows=nrows-1-shift;
        if(keep_rows>rows-1)keep_rows=rows-1;
        if(shift && keep_rows)memmove(&grid[1][0],&grid[1+shift][0],sizeof(Cell)*MAX_COLS*keep_rows);
        unsigned keep_cols=ncols<cols?ncols:cols;
        for(unsigned y=1;y<MAX_ROWS;y++)for(unsigned x=0;x<MAX_COLS;x++)
            if(y>keep_rows || x>=keep_cols)grid[y][x]=Cell{' ',fg,ansi_bg};
        cy-=shift;
        saved_cy=saved_cy>shift?saved_cy-shift:1;
        if(saved_cy>=rows)saved_cy=rows-1;
        if(saved_cx>=cols)saved_cx=cols-1;
        if(wrap_pending && cols>ncols && cx+1<cols)++cx;
        if(cx>=cols)cx=cols-1;
        wrap_pending=false;
    }
    ncols=cols;nrows=rows;
    layout_watermark();
}
void reset_placements() {
    int w=fb_w,h=fb_h,margin=w>=800?64:16;
    auto area=workspace();
    auto reset=[&](Window id,Surface box){placements[unsigned(id)].reset(box,area);};
    int tw=((w-margin*2-16)/int(CW))*int(CW)+16;
    int th=((h-40-int(PANEL_H)-64-int(TITLE_H)-16)/int(CH))*int(CH)+int(TITLE_H)+16;
    reset(Window::Terminal,{margin,40,tw,th});
    reset(Window::Files,{w>=800?80:16,24,w>=800?w-160:w-32,h>=500?h-int(PANEL_H)-72:h-int(PANEL_H)-32});
    int bw=w>=920?840:w-32;
    reset(Window::Browser,{(w-bw)/2,16,bw,h-16-int(PANEL_H)-12});
    int sw=w>=800?640:w-32,sy=h>=320?32:12;
    int sh=area.h-(sy-area.y);
    if(sh>280)sh=280;
    reset(Window::Settings,{(w-sw)/2,sy,sw,sh});
    int jw=w>=800?640:w-32,jh=area.h>=340?340:area.h;
    reset(Window::Assistant,{(w-jw)/2,area.y+(area.h-jh)/2,jw,jh});
    reset(Window::Security,{(w-jw)/2,area.y+(area.h-jh)/2,jw,jh});
    int mw=w>=900?780:w-32,mh=area.h>=480?480:area.h;
    reset(Window::Tasks,{(w-mw)/2,area.y+(area.h-mh)/2,mw,mh});
    int uw=w>=800?600:w-32,uh=area.h>=360?360:area.h;
    reset(Window::Updates,{(w-uw)/2,area.y+(area.h-uh)/2,uw,uh});
}
void layout() {
    view_x=view_y=0;
    if(desktop){reset_placements();terminal_geometry(false);return;}
    ncols=fb_w/CW;nrows=fb_h/CH;
    if(ncols>MAX_COLS)ncols=MAX_COLS;
    if(nrows>MAX_ROWS)nrows=MAX_ROWS;
    if(!ncols)ncols=1;
    if(nrows<2)nrows=2;
    layout_watermark();
}
bool files_grid_active(){return file_icon_view&&files_width()>=600&&files_height()>=242;}
unsigned files_grid_columns(){unsigned w=files_width()-files_sidebar_width();return w>=128?w/128:1;}
unsigned files_page(){
    unsigned page=files_grid_active()?files_grid_columns()*((files_height()-150)/92):(files_height()-150)/28;
    return page?page:1;
}
void update_file_page(){
    unsigned page=files_page();
    file_offset=(file_selected/page)*page;
}

} // namespace desk
