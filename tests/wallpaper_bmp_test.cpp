// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
#include "../common/wallpaper_bmp.h"
#include <cassert>
#include <cstdio>
int main(){
    uint8_t b[70]{};b[0]='B';b[1]='M';b[10]=54;b[14]=40;b[18]=2;b[22]=2;b[26]=1;b[28]=24;
    b[54]=1;b[55]=2;b[56]=3;b[62]=4;b[63]=5;b[64]=6;
    wallpaper_bmp::Image im;
    assert(wallpaper_bmp::parse(b,sizeof(b),im));
    assert(wallpaper_bmp::sample(im,0,0)==0x060504);
    assert(wallpaper_bmp::sample(im,0,1)==0x030201);
    assert(!wallpaper_bmp::parse(b,69,im));
    b[22]=254;b[23]=b[24]=b[25]=255;
    assert(wallpaper_bmp::parse(b,sizeof(b),im)&&im.top_down);
    assert(wallpaper_bmp::sample(im,0,0)==0x030201);
    b[30]=1;assert(!wallpaper_bmp::parse(b,sizeof(b),im));
    b[30]=0;b[10]=12;assert(!wallpaper_bmp::parse(b,sizeof(b),im));
    b[10]=54;b[18]=255;b[19]=255;assert(!wallpaper_bmp::parse(b,sizeof(b),im));
    puts("PASS: bounded 24-bit BMP decoding, row orientation and malformed file rejection");
}
