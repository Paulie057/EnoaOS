// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
#pragma once
#include <stdint.h>
namespace wallpaper_bmp {
constexpr uint64_t MAX_BYTES=8u*1024u*1024u;
struct Image { const uint8_t* pixels=nullptr; uint32_t width=0,height=0,stride=0; bool top_down=false; };
inline uint32_t le(const uint8_t* p,unsigned n){uint32_t v=0;for(unsigned i=0;i<n;i++)v|=uint32_t(p[i])<<(8*i);return v;}
inline bool parse(const uint8_t* p,uint64_t n,Image& out){
    out={};
    if(!p||n<54||n>MAX_BYTES||p[0]!='B'||p[1]!='M')return false;
    uint32_t offset=le(p+10,4),dib=le(p+14,4),w=le(p+18,4),raw=le(p+22,4);
    bool top=raw>0x7fffffffu;
    uint32_t h=top?0u-raw:raw;
    if(dib<40||uint64_t(dib)+14>offset||offset>n||!w||w>1920||!h||h>1080||
       le(p+26,2)!=1||le(p+28,2)!=24||le(p+30,4)!=0)return false;
    uint32_t stride=(w*3+3)&~3u;
    if(uint64_t(stride)*h>n-offset)return false;
    out={p+offset,w,h,stride,top};return true;
}
inline uint32_t sample(const Image& im,uint32_t x,uint32_t y){
    if(!im.pixels||x>=im.width||y>=im.height)return 0;
    const auto* p=im.pixels+(im.top_down?y:im.height-1-y)*im.stride+x*3;
    return (uint32_t(p[2])<<16)|(uint32_t(p[1])<<8)|p[0];
}
}
