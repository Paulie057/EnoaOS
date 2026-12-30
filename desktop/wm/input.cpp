// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Mouse input: pointer, clicks, dragging, resizing, context menus.
#include "../internal.h"

namespace console {
using namespace desk;

void pointer_enable(){pointer_on=true;mx=fb_w/2;my=fb_h/2;draw_pointer();}
int pointer_event(int dx,int dy,uint8_t b){
 if(!desktop||!pointer_on||active_overlay==Overlay::Startup)return 0;
 int old_hover = dock_hit(mx,my);
 hide_pointer();mx+=dx;my+=dy;if(mx<0)mx=0;if(my<0)my=0;if(mx>=int(fb_w))mx=fb_w-1;if(my>=int(fb_h))my=fb_h-1;
 bool click=(b&1)&&!(buttons&1),right=(b&2)&&!(buttons&2);buttons=b;int key=0;
 if(resize_window!=Window::None){
    if(modal()||active_overlay==Overlay::Start||windows.focused()!=resize_window){
        cancel_resize();repaint();return 0;
    }
    auto id=resize_window;
    resize_preview=wm::resized(resize_origin,workspace(),resize_mask,mx-resize_x,my-resize_y,
                               minimum_width(id),minimum_height(id));
    if(!(b&1)){
        // Commit once, so dragging the terminal smaller and larger does not
        // discard text on every intermediate mouse movement.
        if(mx!=resize_x||my!=resize_y){
            placements[unsigned(id)].normal=resize_preview;
            if(id==Window::Terminal)terminal_geometry(true);
            if(id==Window::Files)update_file_page();
        }
        cancel_resize();
    }
    repaint();return 0;
 }
 if(drag!=Window::None){
    if(modal()||active_overlay==Overlay::Start||windows.focused()!=drag){
        cancel_drag();repaint();return 0;
    }
    auto id=drag;
    auto& p=placements[unsigned(id)];
    auto area=workspace();
    if(drag_restore){
        if(!(b&1)){cancel_drag();draw_pointer();return 0;}
        int ddx=mx-(drag_origin.x+grab_x),ddy=my-(drag_origin.y+grab_y);
        if(ddx*ddx+ddy*ddy<36){draw_pointer();return 0;}
        // Like Windows: the window returns to its normal size, keeping the
        // pointer at the same relative spot of the title bar.
        Surface normal=p.normal;
        p.toggle();
        grab_x=drag_origin.w?normal.w*grab_x/drag_origin.w:grab_x;
        if(grab_x>normal.w-CAPTION_W*3)grab_x=normal.w-CAPTION_W*3;
        if(grab_x<8)grab_x=8;
        drag_origin=wm::fit({mx-grab_x,my-grab_y,normal.w,normal.h},area);
        p.normal=drag_origin;
        grab_x=mx-drag_origin.x;grab_y=my-drag_origin.y;
        drag_restore=false;
        if(id==Window::Terminal)terminal_geometry(true);
        if(id==Window::Files)update_file_page();
    }
    auto target=wm::snap_target(area,mx,my,minimum_width(id),minimum_height(id));
    // Snap only after real movement; a simple click near an edge must not tile.
    if(mx==drag_origin.x+grab_x && my==drag_origin.y+grab_y)target=wm::Snap::None;
    if(b&1){
        snap_preview=target;
        p.move(mx-grab_x,my-grab_y,area);
        if(id==Window::Terminal)terminal_geometry(true);
    }else{
        if(target!=wm::Snap::None){
            p.normal=drag_origin; // restore to the rectangle before this drag
            p.snap(target);
        }else p.move(mx-grab_x,my-grab_y,area);
        cancel_drag();
        if(id==Window::Terminal)terminal_geometry(true);
        if(id==Window::Files)update_file_page();
    }
    repaint();return 0;
 }

 if(active_overlay==Overlay::Wizard) {
    auto box=wizard_box(); int x=mx-box.x,y=my-box.y;
    if(wizard_layout>=0 && y>=78 && y<122 && x>=20 && x<20+3*((box.w-40)/3)) {
        int option=(x-20)/((box.w-40)/3);
        if(hovered_option!=option || click) key=1+option;
        hovered_option=option;draw_pointer();return key;
    }
    hovered_option=-1;
    if(click && box.contains(mx,my)) {
        if(y>=box.h-48 && y<box.h-14 && x>=box.w-160 && x<box.w-20) key='\n';
        else if(y>=box.h-48 && x<70) key=27;
        else if(wizard_choices && y>=78 && y<122) key=x<box.w/2?16:14;
    }
    draw_pointer();return key;
 }
 if(desktop_drag>=0){
    if(modal()||active_overlay==Overlay::Start||unsigned(desktop_drag)>=desktop_count){
        desktop_drag=-1;desktop_dragging=false;repaint();return 0;
    }
    int dx=mx-desktop_press_x,dy=my-desktop_press_y;
    if(dx*dx+dy*dy>=36)desktop_dragging=true;
    if(b&1){if(desktop_dragging)repaint();else draw_pointer();return 0;}
    if(desktop_dragging){
        unsigned capacity=desktop_capacity();
        if(capacity>256)capacity=256;
        if(window_at(mx,my)==Window::None){
            for(unsigned slot=0;slot<capacity;slot++){
                if(!shortcut_box(5u+installer_available+slot).contains(mx,my))continue;
                for(unsigned j=0;j<desktop_count;j++)
                    if(int(j)!=desktop_drag&&desktop_slots[j]==slot)desktop_slots[j]=desktop_slots[desktop_drag];
                desktop_slots[desktop_drag]=slot;break;
            }
        }
        desktop_drag=-1;desktop_dragging=false;repaint();return 0;
    }
    // A selected item opens on its next click release; dragging never opens.
    int idx=desktop_drag;desktop_drag=-1;
    if(desktop_selected==idx){
        desktop_pending=desktop_items[idx];desktop_pending_valid=true;desktop_selected=-1;repaint();return DesktopOpen;
    }
    desktop_selected=idx;repaint();return 0;
 }
 if(!modal()){
    if(desktop_menu&&panel_menu){
        if(click){
            int event=0;
            if(desktop_menu_box.contains(mx,my)&&my>=desktop_menu_box.y+6){
                int dy=my-desktop_menu_box.y-6;
                if(dy<76&&dy%38<36)event=dy<38?TasksOpen:30;
            }
            desktop_menu=false;repaint();return event;
        }
        if(!right){repaint();return 0;}
        desktop_menu=false;
    }
    if(right&&my>=int(fb_h)-TASKBAR_H){
        if(active_overlay==Overlay::Start)sync_focus();
        desktop_selected=-1;panel_menu=true;desktop_menu=true;
        desktop_menu_box=wm::fit({mx-80,my-94,224,88},workspace());
        repaint();return 0;
    }
 }
 if(!modal() && active_overlay!=Overlay::Start){
    auto dock=dock_box();
    if(desktop_menu){
        if(click){
            int event=0;
            if(desktop_menu_box.contains(mx,my)){
                int row=(my-desktop_menu_box.y-6)/30;
                if(my>=desktop_menu_box.y+6 && row>=0 && row<5){
                    const int events[]={DesktopFolder,DesktopNewFolder,DesktopRefresh,DesktopTrash,DesktopTemp};event=events[row];
                }
            }
            desktop_menu=false;repaint();return event;
        }
        if(!right){repaint();return 0;}
        desktop_menu=false;
    }
    bool background=my<int(fb_h)-TASKBAR_H && !dock.contains(mx,my) &&
                    window_at(mx,my)==Window::None;
    if(right && !background){repaint();return 0;}
    if(right && background){
        desktop_selected=-1;
        panel_menu=false;
        desktop_menu_box=wm::fit({mx,my,200,162},workspace());
        desktop_menu=true;repaint();return 0;
    }
    if(click && background){
        int item=desktop_item_at(mx,my);
        if(item>=0){
            desktop_drag=item;desktop_press_x=mx;desktop_press_y=my;desktop_dragging=false;
            draw_pointer();return 0;
        }
        if(desktop_selected>=0){desktop_selected=-1;repaint();}
    }
 }
 if(click&&active_overlay!=Overlay::Login&&active_overlay!=Overlay::Update){
 auto dock=dock_box();
 if(dock.contains(mx,my)){
    int hit=dock_hit(mx,my);
    if(hit==TaskStart)key=31;
    else if(hit==TaskNet)key=29;
    else if(hit==TaskLang)key=30;
    else if(hit==TaskDesktop){
        // Show desktop; a second click brings the windows back.
        if(windows.count()){for(unsigned i=0;i<windows.count();i++)peek_saved[i]=windows.at(i);peek_count=windows.count();windows.minimize_all();}
        else{for(unsigned i=0;i<peek_count;i++)if(windows.opened(peek_saved[i]))windows.show(peek_saved[i]);peek_count=0;}
        sync_focus();repaint();return 0;
    }
    else if(hit>=TaskItem){
        unsigned list[TASK_APP_COUNT],n=task_items(list),idx=unsigned(hit-TaskItem);
        if(idx<n){
            const auto& a=TASK_APPS[list[idx]];
            if(task_running(a)){
                // Taskbar button: focused window minimizes, any other comes to the front.
                if(task_focused(a)&&windows.visible(a.win))windows.minimize(a.win);
                else windows.show(a.win);
                peek_count=0;sync_focus();repaint();return 0;
            }
            key=a.key;
        }
    }
 }
 else if(active_overlay!=Overlay::Start && window_at(mx,my)!=Window::None && window_at(mx,my)!=windows.focused()) {
    int caption=title_button_at(mx,my);
    open_window(window_at(mx,my)); // a click raises the background window
    if(caption>=0){
        title_hover=-1;
        if(caption%4==0)close_focused();else if(caption%4==1)toggle_maximize_focused();else minimize_focused();
    }
    repaint(); return 0;
 }
 else if((key=exposed_shortcut(mx,my))!=0) { /* launch on uncovered desktop */ }
 else if(active_overlay!=Overlay::Start && window_at(mx,my)!=Window::None &&
         !placements[unsigned(windows.focused())].arranged() &&
         wm::resize_edges(window_box(windows.focused()),mx,my)){
    resize_window=windows.focused();
    resize_origin=resize_preview=window_box(resize_window);
    resize_mask=wm::resize_edges(resize_origin,mx,my);
    resize_x=mx;resize_y=my;repaint();return 0;
 }
 else if(active_overlay!=Overlay::Start && window_at(mx,my)!=Window::None &&
         my<window_box(windows.focused()).y+int(TITLE_H)) {
    auto id=windows.focused(); auto box=window_box(id);
    int xx=mx-box.x, yy=my-box.y;
    int caption=title_button_at(mx,my);
    uint64_t now=uptime_ms();
    bool second=enoa_uptime_ms && title_click_window==id && now-title_click_ms<=500 &&
                (mx-title_click_x)*(mx-title_click_x)+(my-title_click_y)*(my-title_click_y)<=36;
    title_click_window=id;title_click_ms=now;title_click_x=mx;title_click_y=my;
    if(caption>=0){
        title_hover=-1;title_click_window=Window::None;
        if(caption%4==0)close_focused();else if(caption%4==1)toggle_maximize_focused();else minimize_focused();
    }
    else if(second){title_click_window=Window::None;toggle_maximize_focused();}   // double-click on the title
    else{
        drag=id;drag_origin=box;grab_x=xx;grab_y=yy;snap_preview=wm::Snap::None;
        drag_restore=placements[unsigned(id)].arranged();
    }
 }
 else if(active_overlay==Overlay::Files){
 auto box=window_box(Window::Files);int x=box.x,y=box.y,w=box.w,h=box.h;
 if(home_layout()){
    if(mx>=x+16&&mx<x+184&&my>=y+166&&my<y+166+int(profile::QUICK_COUNT)*28){
        unsigned i=(my-y-166)/28;if(home_info.folders&(1u<<i))key=profile::FOLDERS[i].key;
    }else if(mx>=x+16&&mx<x+184&&my>=y+366&&my<y+404)key=FilesList;
    else if(home_volume(box).contains(mx,my))key=24;
    else if(home_security(box).contains(mx,my))key=SecurityOpen;
    else for(unsigned i=0;i<5;i++)if(home_tile(box,i).contains(mx,my)&&(home_info.folders&(1u<<home_order[i]))){key=profile::FOLDERS[home_order[i]].key;break;}
    draw_pointer();return key;
 }
 if(mx>=x&&mx<x+w&&my>=y&&my<y+h){
 if(my>=y+36&&my<y+68){int xx=mx-x;if(xx<112)key='\b';else if(xx<216)key=18;else if(file_trash_view||file_temp_view){if(file_trash_view&&xx<300)key=FileRestore;else if(xx<(file_trash_view?368:300))key=FileDelete;else if(w>=600&&xx>=392&&xx<504)key=FileClear;}else if(w>=600){if(xx<320)key=15;else if(xx<432)key=3;else if(xx<512)key=22;else if(xx<600)key=FileTrash;}else if(xx<304)key=FileTrash;}
 else if(!file_editing&&!file_preview[0]&&w>=600&&h>=242&&my>=y+72&&my<y+100&&mx>=x+w-64){file_icon_view=!file_icon_view;update_file_page();repaint();return 0;}
 else if(files_sidebar_width()&&mx<x+int(files_sidebar_width())&&my>=y+108){
    if(my>=y+int(PLACE_TOP)){
        unsigned place=(my-y-PLACE_TOP)/PLACE_H;
        if(place<files_place_count())key=files_place_key(place);
    }
 }
 else if(my>=y+108&&my<y+h-42&&!file_preview[0]&&!file_editing){unsigned row=(my-y-108)/28+file_offset;
 if(files_grid_active()){unsigned columns=files_grid_columns(),cell=(w-files_sidebar_width())/columns;unsigned col=(mx-x-files_sidebar_width())/cell;if(col>=columns)col=columns-1;row=file_offset+((my-y-108)/92)*columns+col;}
 if(row<file_count&&row<file_offset+files_page()){if(row==file_selected)key='\n';else{file_selected=row;key=25;}}}
 }
 }else if(active_overlay==Overlay::Start&&launcher_spacious()){
    auto b=launcher_box();
    if(!b.contains(mx,my)){sync_focus();repaint();}
    else{
        for(unsigned i=0;i<8;i++)if(launcher_tile(b,i).contains(mx,my)){selection=launcher_order[i];key='\n';break;}
        if(launcher_dashboard())for(unsigned i=0;i<3;i++)if(launcher_quick(b,i).contains(mx,my)){selection=launcher_quick_order[i];key='\n';break;}
        for(unsigned i=0;i<2;i++)if(launcher_action(b,i).contains(mx,my)){selection=i?3:2;key='\n';break;}
    }
 }
 else if(active_overlay==Overlay::Start){auto b=launcher_box();int cy=b.y+(b.h>200?84:48),cw=(b.w-56)/4,ch=b.h>200?92:66;
 if(b.contains(mx,my)){if(my>=b.y+12&&my<b.y+40&&mx>=b.x+b.w-216&&mx<b.x+b.w-16){selection=mx>=b.x+b.w-112?6:7;key='\n';}
 else if(my>=cy&&my<cy+ch){for(unsigned i=0;i<4;i++)if(mx>=b.x+16+int(i)*(cw+8)&&mx<b.x+16+int(i)*(cw+8)+cw){unsigned order[]={0,4,5,1};selection=order[i];key='\n';}}
 else if(my>=b.y+b.h-44&&my<b.y+b.h-16){int fw=(b.w-48)/3;
    if(mx>=b.x+16&&mx<b.x+16+fw){selection=8;key='\n';}
    else if(mx>=b.x+24+fw&&mx<b.x+24+2*fw){selection=2;key='\n';}
    else if(mx>=b.x+32+2*fw&&mx<b.x+32+3*fw){selection=3;key='\n';}}}
 else {sync_focus();repaint();}}
 else if(active_overlay==Overlay::Updates){
    auto box=window_box(Window::Updates);
    const int events[]={UpdatesCheck,UpdatesDownload,UpdatesChannel};
    for(unsigned i=0;i<3;i++)if(updates_button(box,i).contains(mx,my)&&update_button_enabled(i)){key=events[i];break;}
 }
 else if(active_overlay==Overlay::Security){
    if(security_scan_button(window_box(Window::Security)).contains(mx,my)&&security_result!=SecurityResult::Scanning)
        key=SecurityScan;
 }
 else if(active_overlay==Overlay::Assistant){
    auto box=window_box(Window::Assistant);
    const int events[]={AssistantVersion,AssistantMemory,AssistantProject};
    for(unsigned i=0;i<3;i++)if(assistant_card(box,i).contains(mx,my)){key=events[i];break;}
 }
 else if(active_overlay==Overlay::Settings){
    auto box=window_box(Window::Settings);
    if(box.contains(mx,my)){
        int yy=my-box.y;
        if(personalization){
            if(!wallpaper_edit&&yy>=36&&yy<156&&(yy-36)%30<27){selection=settings_selection=(yy-36)/30;key='\n';}
            draw_pointer();return key;
        }
        int first=box.h<232?62:72,second=box.h<232?112:136;
        if(yy>=first&&yy<first+28){selection=settings_selection=0;key='\n';}
        else if(yy>=second&&yy<second+28){selection=settings_selection=1;key='\n';}
        else {int third=box.h<232?162:200;if(yy>=third&&yy<third+28){selection=settings_selection=2;key='\n';}}
    }
 }
 else if(active_overlay==Overlay::Browser) {
    auto w=browser_box();
    if(w.contains(mx,my)) {
        if(my>=w.y+36 && my<w.y+72) key=mx<w.x+56?6:mx>=w.x+w.w-62?7:12;
        else if(my>=w.y+w.h-34) key=mx<w.x+w.w/2?'\t':'\n';
    }
 }

 }
 int menu_hover=-1;                                  // Start menu entries light up under the pointer
 if(active_overlay==Overlay::Start&&launcher_dashboard()){
    auto lb=launcher_box();
    for(unsigned i=0;i<8;i++)if(launcher_tile(lb,i).contains(mx,my))menu_hover=int(i);
    for(unsigned i=0;i<3;i++)if(launcher_quick(lb,i).contains(mx,my))menu_hover=10+int(i);
    for(unsigned i=0;i<2;i++)if(launcher_action(lb,i).contains(mx,my))menu_hover=20+int(i);
 }
 static int start_hover=-1;
 bool menu_changed=menu_hover!=start_hover;start_hover=menu_hover;
 int caption_hover=(!modal()&&active_overlay!=Overlay::Start&&drag==Window::None&&resize_window==Window::None)?title_button_at(mx,my):-1;
 bool caption_changed=caption_hover!=title_hover;
 title_hover=caption_hover;
 if(active_overlay!=Overlay::Login && active_overlay!=Overlay::Update && (old_hover!=dock_hit(mx,my)||caption_changed||menu_changed))
     repaint();
 else draw_pointer();
 return key;
}

} // namespace console
