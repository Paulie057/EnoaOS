// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Windows-style taskbar: Start, pinned/running buttons, tray, show desktop,
// the Start menu anchored above the Start button, and the taskbar menu.
#include "../kernel/drivers/console.h"
#include <cassert>
#include <vector>
#include <cstdio>
int main(){for(unsigned w:{400u,800u,1280u})for(unsigned h:{300u,600u,800u}){
 std::vector<uint32_t> p(w*h+32);enoa::Framebuffer fb{};fb.virt=(uint64_t)(p.data()+16);fb.width=w;fb.height=h;fb.pitch=w*4;fb.format=enoa::FB_BGRX;
 console::init(fb);console::set_desktop(true);console::pointer_enable();
 auto click=[](int x,int y){console::pointer_event(-2000,-2000,0);int e=console::pointer_event(x,y,1);console::pointer_event(0,0,0);return e;};
 const int bar=int(h)-24;                                  // middle of the 48 px taskbar
 // Pinned buttons launch their app; they must not run into the tray on narrow screens.
 const int clock_x=int(w)-100,lang_x=clock_x-40,net_w=w>=900?116:40,net_x=lang_x-net_w-2;
 const int room=(net_x-52)/48,pinned[]={28,20,2,5};
 console::show_terminal(false);                            // Terminal runs, minimized
 for(int i=0;i<4&&i<room;i++){
   int e=click(52+i*48+24,bar);
   if(i==1){assert(e==0&&console::terminal_visible());console::show_terminal(false);}   // restored, not relaunched
   else assert(e==pinned[i]);
 }
 assert(click(26,bar)==31);                                // Start
 assert(click(net_x+net_w/2,bar)==29);                     // network
 assert(click(lang_x+19,bar)==30);                         // keyboard layout -> settings
 // Start menu sits above the Start button, bottom-left.
 console::FileRow rows[1]{};console::show_files("/",rows,1,0,"","test");console::toggle_start();
 for(int i=0;i<4;i++)console::animation_tick();
 assert(console::overlay()==console::Overlay::Start);
 const bool wide=w>=640&&h>=500;
 int lw=wide?(w>=700?640:int(w)-16):int(w)-16,lh=wide?(int(h)-64>432?432:int(h)-64):188,ly=int(h)-48-8-lh,lx=8;
 if(wide){
   int cw=(lw-64)/4;
   assert(click(lx+20+cw+8+cw/2,ly+52+20)=='\n');assert(console::selected_item()==4);   // Soubory tile
   int qw=(lw-56)/3;const unsigned expected[]={1,9,8};
   for(int i=0;i<3;i++){assert(click(lx+20+i*(qw+8)+qw/2,ly+290+26)=='\n');assert(console::selected_item()==expected[i]);}
   assert(click(lx+lw-244+114+50,ly+lh-50+18)=='\n');assert(console::selected_item()==3);   // Vypnout
 }else{
   int cw=(lw-56)/4;
   assert(click(lx+16+cw+8+cw/2,ly+48+20)=='\n');assert(console::selected_item()==4);
 }
 console::toggle_start();assert(console::overlay()==console::Overlay::Files);
 // A running app's taskbar button minimizes it when focused and restores it otherwise.
 if(room>=1){
   assert(click(52+24,bar)==0);assert(console::overlay()!=console::Overlay::Files);
   assert(click(52+24,bar)==0);assert(console::overlay()==console::Overlay::Files);
 }
 // The right edge shows the desktop; a second click brings the windows back.
 assert(click(int(w)-3,bar)==0);assert(console::overlay()==console::Overlay::None&&!console::terminal_visible());
 assert(click(int(w)-3,bar)==0);assert(console::overlay()==console::Overlay::Files);
 console::show_terminal(false);
 int shortcut_rows=(int(h)-24-48)/88, shortcuts[]={28,20,2,30};
 for(int i=0;i<4;i++)assert(click(56+(i/shortcut_rows)*92,12+26+(i%shortcut_rows)*88)==shortcuts[i]);
 console::show_browser("enoa:start","Test","Ctrl+L",false,0);
 assert(console::overlay()==console::Overlay::Browser);
 int bw=w>=920?840:w-32,bx=(w-bw)/2;
 assert(click(bx+100,16+50)==12);assert(click(bx+bw-32,16+50)==7);
 console::show_terminal(false);
 // Right-click on the taskbar opens its menu above the bar; use the painted rows.
 auto right=[](int x,int y){console::pointer_event(-2000,-2000,0);assert(console::pointer_event(x,y,2)==0);console::pointer_event(0,0,0);};
 int menu_y=int(h)-48-88;                                  // fitted above the taskbar
 right(int(w)/2,bar);
 assert(click(int(w)/2,menu_y+6+18)==console::TasksOpen);
 right(int(w)/2,bar);
 assert(click(int(w)/2,menu_y+44+18)==30);
 right(int(w)/2,bar);
 assert(console::dismiss_context_menu());
 assert(!console::dismiss_context_menu());
 console::show_personalization("default","ocean","");
 assert(console::personalization_open());
 console::select_item(3);assert(console::selected_item()==3);
 console::show_personalization("default","ocean","","/image.bmp");
 console::show_settings("CZ","default","Free");
 assert(!console::personalization_open()&&console::selected_item()==1);
 console::show_login("paulie",0,false,"");
 assert(click(26,bar)==0 && click(56,38)==0);
 for(int i=0;i<16;i++){assert(p[i]==0);assert(p[w*h+16+i]==0);}
 }puts("PASS: taskbar buttons, tray, show desktop, Start menu above the Start button, taskbar menu, framebuffer bounds");}
