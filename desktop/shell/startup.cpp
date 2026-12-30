// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Startup animation.
#include "../internal.h"

namespace desk {

bool startup_welcome=false;
unsigned startup_frame=0;
void paint_startup(){
    constexpr unsigned bg=0x07121D,dim=0x18394C,teal=0x70D6E6;
    console::fill_rect(0,0,fb_w,fb_h,bg);
    int w=fb_w,h=fb_h,cx=w/2,cy=h/2-24;
    int radius=h<400?h/5:h/4;if(radius>w/5)radius=w/5;if(radius>132)radius=132;
    unsigned phase=startup_frame;
    for(int x=0;x<w;x+=48)console::fill_rect(x,0,1,h,0x0C2030);
    for(int y=0;y<h;y+=32)console::fill_rect(0,y,w,1,0x0C2030);
    // Integer radial geometry, no floating point or unbounded allocation.
    for(int dy=-radius-4;dy<=radius+4;dy++)for(int dx=-radius-4;dx<=radius+4;dx++){
        int d=dx*dx+dy*dy;
        unsigned color=0;
        if(d>=(radius-1)*(radius-1)&&d<=(radius+1)*(radius+1))color=dim;
        int r=radius-10;
        if(d>=(r-2)*(r-2)&&d<=(r+1)*(r+1)){
            unsigned sector=(dy<0?0:4)+(dx<0?0:2)+((dx<0?-dx:dx)>(dy<0?-dy:dy)?1:0);
            color=((sector+phase)%8<3)?teal:0x245568;
        }
        r=radius-22;
        if(d>=(r-1)*(r-1)&&d<=r*r)color=0x32677D;
        r=radius-28;
        if(d<=r*r)color=0x0D2433;
        if(color)console::fill_rect(cx+dx,cy+dy,1,1,color);
    }
    const int wave[]={9,15,28,44,31,16,8};
    for(int i=0;i<7;i++){
        int height=wave[(i+phase)%7]*radius/75;
        round_rect(cx+(i-3)*9-2,cy-height/2,4,height,2,teal);
    }
    auto centered=[&](int y,const char* label,unsigned color,unsigned scale){
        int n=strlen(label)*8*scale;
        if(n>w-16){scale=1;n=strlen(label)*8;}
        if(n<=w-16)scaled_text((w-n)/2,y,label,color,scale);
    };
    scaled_text(16,16,"ENOA SYSTEMS",0x74B6C7,1);
    centered(cy+radius+12,startup_welcome?"EnoaK":"EnoaOS",teal,2);
    centered(cy+radius+48,startup_welcome?"Welcome to EnoaOS.":"System ready",0xE2F4FA,1);
    centered(h-42,startup_welcome?"SESSION AUTHENTICATED":"LOCAL STARTUP",0x6593A7,1);
    int bw=w/3;
    round_rect((w-bw)/2,h-17,bw,4,2,dim);
    int progress=bw*int(phase+1)/int(console::STARTUP_FRAMES);
    if(progress>0)round_rect((w-bw)/2,h-17,progress,4,2,teal);
}

} // namespace desk
