// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// EnoaK assistant window.
#include "../internal.h"

namespace desk {

char assistant_question[160]{},assistant_answer[640]{};
void assistant_text(int x,int y,int width,int lines,const char* input,unsigned color,unsigned bg){
    if(width<8||lines<1)return;
    unsigned cap=unsigned(width/8);
    if(cap>120)cap=120;
    utf8::Decoder dec;char line[481]{};unsigned len=0,n=0;int row=0;
    for(const char* p=input;*p&&row<lines;p++){
        uint32_t cp;if(!dec.feed(uint8_t(*p),cp))continue;
        if(cp=='\n'||n==cap){
            line[len]=0;text(x,y+row*18,line,color,bg);++row;len=n=0;
            if(row>=lines)break;
            if(cp=='\n')continue;
        }
        if(cp<32||cp==127)cp=' ';
        char bytes[4];unsigned m=utf8::encode(cp,bytes);
        for(unsigned i=0;i<m;i++)line[len++]=bytes[i];++n;
    }
    if(row<lines){line[len]=0;text(x,y+row*18,line,color,bg);}
}
Surface assistant_card(Surface b,unsigned i){
    int cell=(b.w-32)/3;
    return {b.x+16+int(i)*cell,b.y+b.h-42,cell-4,28};
}
void paint_assistant(){
    auto b=window_box(Window::Assistant);
    constexpr unsigned bg=0xE9F3FB,field=0xF9FCFF;
    shadow(b.x,b.y,b.w,b.h);
    round_rect(b.x,b.y,b.w,b.h,12,bg);
    console::fill_rect(b.x,b.y,b.w,32,0xBFD9EE);
    text(b.x+12,b.y+8,"EnoaK",0x235C76,0xBFD9EE);
    title_controls(b.x,b.y,b.w,Window::Assistant);
    scaled_text(b.x+16,b.y+40,"Offline | Asistent EnoaOS",0x235C76,1);
    round_rect(b.x+16,b.y+62,b.w-32,30,7,0x9BBFD9);
    round_rect(b.x+17,b.y+63,b.w-34,28,6,field);
    const char* q=assistant_question[0]?assistant_question:"Napiš dotaz a stiskni Enter";
    // Show the tail of a long input, never start on a UTF-8 continuation byte.
    unsigned len=strlen(q),cap=unsigned(b.w-52)/8;
    if(len>cap){q+=len-cap;while((uint8_t(*q)&0xc0)==0x80)++q;}
    assistant_text(b.x+24,b.y+69,b.w-48,1,q,0x183A56,field);
    int h=b.h-148;
    if(h>0)assistant_text(b.x+16,b.y+104,b.w-32,h/18,assistant_answer,0x24465F,bg);
    const char* labels[]={"Verze","Paměť","Projekt"};
    for(unsigned i=0;i<3;i++){auto r=assistant_card(b,i);round_rect(r.x,r.y,r.w,r.h,6,0xC9DFF0);text(r.x+8,r.y+6,labels[i],0x234760,0xC9DFF0);}
}

} // namespace desk

namespace console {
using namespace desk;

void show_assistant(const char* question,const char* answer){
    if(!desktop)return;
    auto copy=[](char* dst,unsigned cap,const char* src){
        unsigned i=0;for(;src&&src[i]&&i+1<cap;i++)dst[i]=src[i];dst[i]=0;
    };
    copy(assistant_question,sizeof assistant_question,question);
    copy(assistant_answer,sizeof assistant_answer,answer);
    open_window(Window::Assistant);repaint();
}

} // namespace console
