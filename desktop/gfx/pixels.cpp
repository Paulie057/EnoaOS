// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Pixel format, colour mixing and the mouse pointer.
#include "../internal.h"

namespace desk {

void hide_pointer(){if(!pointer_drawn)return;
 for(int y=0;y<22;y++)for(int x=0;x<16;x++){int xx=oldx+x,yy=oldy+y;if(xx>=int(fb_w)||yy>=int(fb_h))continue;auto* p=line_ptr(yy)+xx;unsigned i=y*16+x;if(*p==painted_pointer[i])*p=saved_pointer[i];}pointer_drawn=false;}
void draw_pointer(){if(!pointer_on||!desktop||pointer_drawn||active_overlay==console::Overlay::Startup)return;oldx=mx;oldy=my;
 for(int y=0;y<22;y++)for(int x=0;x<16;x++){int xx=mx+x,yy=my+y;if(xx>=int(fb_w)||yy>=int(fb_h))continue;auto* p=line_ptr(yy)+xx;unsigned i=y*16+x;saved_pointer[i]=*p;if((y<18&&x<=y/2)||(y>=12&&x>=5&&x<=7))*p=px(x==0||x==y/2?0x101827:0xFFFFFF);painted_pointer[i]=*p;}pointer_drawn=true;}

} // namespace desk
