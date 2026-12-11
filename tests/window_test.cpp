// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../kernel/drivers/console.h"
#include "../common/profile.h"
#include <cassert>
#include <vector>
#include <cstdio>
int main(){for(unsigned w:{400u,800u,1280u}){
 unsigned h=600;std::vector<uint32_t> p(w*h+32);enoa::Framebuffer fb{};fb.virt=(uint64_t)(p.data()+16);fb.width=w;fb.height=h;fb.pitch=w*4;fb.format=enoa::FB_BGRX;
 console::init(fb);console::set_desktop(true);console::show_terminal(false);console::pointer_enable();console::FileRow rows[1]{};
 console::show_files("/home/test",rows,1,0,"","test");console::pointer_event(-2000,-2000,0);
 int x=w>=800?80:16;console::pointer_event(x+40,60,1);console::pointer_event(0,20,1);console::pointer_event(0,0,0);
 console::pointer_event(-2000,-2000,0);
 assert(console::pointer_event(x+30,115,1)=='\b');console::pointer_event(0,0,0);
 // The sidebar and pointer hit boxes must share the relocated window origin.
 if(w>=800){
   const int keys[]={23,24,1,6,7,12,17,19,21};
   for(unsigned i=0;i<2+profile::QUICK_COUNT;i++){
     console::pointer_event(-2000,-2000,0);
     assert(console::pointer_event(x+44,68+144+int(i)*26+12,1)==keys[i]);
     console::pointer_event(0,0,0);
   }
   console::pointer_event(-2000,-2000,0);
   assert(console::pointer_event(x+44,68+120,1)==0); // heading is not a shortcut
   console::pointer_event(0,0,0);
 }
 console::show_files("/home/test",rows,1,0,"","name","NewFolder");
 assert(console::overlay()==console::Overlay::Files);
 for(int i=0;i<16;i++){assert(p[i]==0);assert(p[w*h+16+i]==0);}
 }puts("PASS: file-window drag, relocated toolbar hit test, folder input, framebuffer guards");}
