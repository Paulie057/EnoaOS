// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../kernel/drivers/console.h"
#include <cassert>
#include <vector>
#include <cstdio>
int main(){for(unsigned w:{400u,800u,1280u})for(unsigned h:{300u,600u,800u}){
 std::vector<uint32_t> p(w*h+32);enoa::Framebuffer fb{};fb.virt=(uint64_t)(p.data()+16);fb.width=w;fb.height=h;fb.pitch=w*4;fb.format=enoa::FB_BGRX;
 console::init(fb);console::set_desktop(true);console::pointer_enable();int dw=w>=680?612:w-24,x=(w-dw)/2,step=(dw-16)/10;
 for(int i=0;i<10;i++){console::pointer_event(-2000,-2000,0);int keys[]={31,20,28,30,2,5,console::DesktopTrash,console::AssistantOpen,console::SecurityOpen,console::TasksOpen};assert(console::pointer_event(x+8+i*step+step/2,h-38,1)==keys[i]);console::pointer_event(0,0,0);}
 console::FileRow rows[1]{};console::show_files("/",rows,1,0,"","test");console::toggle_start();assert(console::overlay()==console::Overlay::Start);
 bool wide=w>=640&&h>=500,dashboard=w>=1000&&h>=700;int lw=dashboard?w*64/100:wide?(w>=780?720:w-32):w-32,lh=dashboard?h*76/100:wide?324:188,ly=int(h)-72-lh-12;if(ly<32)ly=32;int lx=(w-lw)/2,cw=dashboard?(lw*66/100-56)/4:(lw-56)/4,cy=ly+(dashboard?122:wide?76:48);
 console::pointer_event(-2000,-2000,0);assert(console::pointer_event(lx+(dashboard?20:16)+cw+8+cw/2,cy+20,1)=='\n');assert(console::selected_item()==4);console::pointer_event(0,0,0);
 if(dashboard){
   for(int i=0;i<3;i++){
     console::pointer_event(-2000,-2000,0);
     assert(console::pointer_event(lx+lw*66/100+30,ly+135+i*58,1)=='\n');
     const unsigned expected[]={1,9,8};assert(console::selected_item()==expected[i]);
     console::pointer_event(0,0,0);
   }
 }
 console::toggle_start();assert(console::overlay()==console::Overlay::Files);
 console::show_terminal(false);
 auto click=[](int x,int y) {console::pointer_event(-2000,-2000,0);return console::pointer_event(x,y,1);};
 int shortcut_rows=(h-44-72)/88, shortcuts[]={28,20,2,30};
 for(int i=0;i<4;i++)assert(click(56+(i/shortcut_rows)*92,70+(i%shortcut_rows)*88)==shortcuts[i]);
 assert(click(w-200,14)==29);assert(click(w-128,14)==30);assert(click(28,14)==31);
 console::show_browser("enoa:start","Test","Ctrl+L",false,0);
 assert(console::overlay()==console::Overlay::Browser);
 int bw=w>=920?840:w-32,bx=(w-bw)/2;
 assert(click(bx+100,90)==12);assert(click(bx+bw-32,90)==7);
 console::show_terminal(false);
 // Right-click the top Start button; use exact painted menu rows.
 auto right=[](int x,int y){console::pointer_event(-2000,-2000,0);assert(console::pointer_event(x,y,2)==0);console::pointer_event(0,0,0);};
 right(28,14);
 assert(click(60,50)==console::TasksOpen);
 right(28,14);
 assert(click(60,88)==30);
 // Bottom panel context menu is available outside the launcher as well.
 right(w/2,h-30);
 assert(console::dismiss_context_menu());
 assert(!console::dismiss_context_menu());
 console::show_personalization("default","ocean","");
 assert(console::personalization_open());
 console::select_item(3);assert(console::selected_item()==3);
 console::show_personalization("default","ocean","","/image.bmp");
 console::show_settings("CZ","default","Free");
 assert(!console::personalization_open()&&console::selected_item()==1);
 console::show_login("paulie",0,false,"");
 assert(click(w-200,14)==0 && click(56,70)==0);
 for(int i=0;i<16;i++){assert(p[i]==0);assert(p[w*h+16+i]==0);}
 }puts("PASS: responsive dock actions, launcher file card, return to previous window, framebuffer bounds");}
