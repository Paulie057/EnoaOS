// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../kernel/drivers/console.h"
#include <cassert>
#include <vector>
#include <cstdio>
int main(){for(unsigned w:{400u,800u,1280u})for(unsigned h:{300u,600u,800u}){
 std::vector<uint32_t> p(w*h+32);enoa::Framebuffer fb{};fb.virt=(uint64_t)(p.data()+16);fb.width=w;fb.height=h;fb.pitch=w*4;fb.format=enoa::FB_BGRX;
 console::init(fb);console::set_desktop(true);console::pointer_enable();int dockw=w>=640?544:w-32,x=(w-dockw)/2,step=(dockw-16)/4;
 for(int i=0;i<4;i++){console::pointer_event(-2000,-2000,0);int keys[]={31,20,28,30};assert(console::pointer_event(x+8+i*step+step/2,h-38,1)==keys[i]);console::pointer_event(0,0,0);}
 console::FileRow rows[1]{};console::show_files("/",rows,1,0,"","test");console::toggle_start();assert(console::overlay()==console::Overlay::Start);
 int lw=w>=640?560:w-32,lh=h>=500?248:188,ly=int(h)-72-lh-12;if(ly<32)ly=32;int lx=(w-lw)/2,cw=(lw-48)/3,cy=ly+(lh>200?84:48);
 console::pointer_event(-2000,-2000,0);assert(console::pointer_event(lx+16+cw+8+cw/2,cy+20,1)=='\n');assert(console::selected_item()==4);console::pointer_event(0,0,0);
 console::toggle_start();assert(console::overlay()==console::Overlay::Files);
 for(int i=0;i<16;i++){assert(p[i]==0);assert(p[w*h+16+i]==0);}
 }puts("PASS: responsive dock actions, launcher file card, return to previous window, framebuffer bounds");}
