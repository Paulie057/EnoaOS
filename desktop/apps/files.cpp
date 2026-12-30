// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Enoa Soubory (file manager) window.
#include "../internal.h"

namespace desk {

unsigned files_sidebar_width() {
    return files_width()>=640 && files_height()>=220 && !file_editing && !file_preview[0] ? 152 : 0;
}
unsigned files_place_count() {
    if(!files_sidebar_width()) return 0;
    unsigned room=(files_height()-32-PLACE_TOP)/PLACE_H;
    unsigned total=2+profile::QUICK_COUNT;
    total+=4;
    return room<total?room:total;
}
int files_place_key(unsigned i) {
    if(i==2+profile::QUICK_COUNT)return console::DesktopTrash;
    if(i==3+profile::QUICK_COUNT)return console::DesktopTemp;
    if(i==4+profile::QUICK_COUNT)return console::DesktopPrograms;
    if(i==5+profile::QUICK_COUNT)return console::DesktopProgramData;
    return i==0?23:i==1?24:int(profile::FOLDERS[i-2].key);
}
bool home_layout(){return files_home&&files_width()>=780&&files_height()>=420;}
Surface home_tile(Surface b,unsigned i){
    int side=192,step=(b.w-side-40)/5;
    return {b.x+side+16+int(i)*step,b.y+192,step-8,78};
}
Surface home_volume(Surface b){return {b.x+208,b.y+302,b.w-224,64};}
Surface home_security(Surface b){return {b.x+208,b.y+376,b.w-224,32};}
void paint_files_home(){
    auto b=window_box(Window::Files);
    constexpr unsigned bg=0xE0F2FE,bar=0xC8DFEF,ink=0x0F172A,muted=0x415B71,card=0xF9FCFF;
    shadow(b.x,b.y,b.w,b.h);round_rect(b.x,b.y,b.w,b.h,16,bg);
    round_rect(b.x,b.y,b.w,42,16,bar);
    console::fill_rect(b.x,b.y+24,b.w,18,bar);
    app_icon(b.x+12,b.y+4,1,24);body_text(b.x+44,b.y+7,b.w-160,"Soubory",ink);
    title_controls(b.x,b.y,b.w,Window::Files);
    round_rect(b.x+12,b.y+42,b.w-24,36,9,card);
    body_text(b.x+24,b.y+50,b.w-48,"Domů / Tento počítač",ink);
    round_rect(b.x+8,b.y+88,184,b.h-100,10,0xD5E7F5);
    round_rect(b.x+16,b.y+98,168,32,7,0xB3D8F5);
    body_text(b.x+28,b.y+105,148,"Domů",ink);
    body_text(b.x+24,b.y+141,156,"Rychlý přístup",muted);
    for(unsigned i=0;i<profile::QUICK_COUNT;i++){
        unsigned y=b.y+166+i*28;
        app_icon(b.x+24,y+2,home_icons[i],20);
        body_text(b.x+54,y+3,130,profile::FOLDERS[i].label,ink);
    }
    round_rect(b.x+16,b.y+366,168,34,7,0xC6DFF0);
    body_text(b.x+24,b.y+373,156,"Všechny soubory",ink);
    int x=b.x+208,w=b.w-224;
    round_rect(x,b.y+88,w,76,10,0xCDE5F4);
    app_icon(x+12,b.y+103,3,44);
    display_text(x+68,b.y+102,w-84,"Vítejte v EnoaOS",0x102D43);
    body_text(x+68,b.y+136,w-84,"Vaše soubory a projekty na jednom místě.",muted);
    body_text(x,b.y+172,w,"Rychlý přístup",ink);
    for(unsigned i=0;i<5;i++){
        auto t=home_tile(b,i);unsigned id=home_order[i];
        bool exists=home_info.folders&(1u<<id);
        round_rect(t.x,t.y,t.w,t.h,9,exists?card:0xDAE6EE);
        app_icon(t.x+(t.w-38)/2,t.y+6,home_icons[id],38);
        const char* label=profile::FOLDERS[id].label;
        unsigned label_width=body_width(label);
        int inset=label_width<unsigned(t.w-12)?(t.w-label_width)/2:6;
        body_text(t.x+inset,t.y+48,t.w-inset-6,label,exists?ink:muted);
    }
    body_text(x,b.y+280,w,"Systémová jednotka",ink);
    auto v=home_volume(b);round_rect(v.x,v.y,v.w,v.h,9,card);
    app_icon(v.x+12,v.y+9,14,46);
    body_text(v.x+70,v.y+6,v.w-82,"EnoaOS /",ink);
    body_text(v.x+70,v.y+25,v.w-82,home_info.capacity,muted);
    if(home_info.total){
        uint64_t free=home_info.free>home_info.total?home_info.total:home_info.free;
        unsigned pct=unsigned((home_info.total-free)/(home_info.total/100+1));if(pct>100)pct=100;
        round_rect(v.x+70,v.y+48,v.w-82,6,3,0xD4E5F0);
        if(pct)round_rect(v.x+70,v.y+48,(v.w-82)*pct/100,6,3,0x3989CA);
    }
    auto sec=home_security(b);round_rect(sec.x,sec.y,sec.w,sec.h,8,0xC9E9E8);
    app_icon(sec.x+8,sec.y+4,8,24);
    body_text(sec.x+40,sec.y+7,sec.w-52,"Enoa Security | Ruční kontrola",0x235C60);
}
void paint_files(){
 if(home_layout()){paint_files_home();return;}
 auto box=window_box(Window::Files);unsigned x=box.x,y=box.y,w=box.w,h=box.h;
 unsigned side=files_sidebar_width();
 constexpr unsigned APP_BG=0xE9F3FB;
 shadow(x,y,w,h);round_rect(x,y,w,h,12,APP_BG);
 unsigned title=windows.focused()==Window::Files?0xBFD9EE:0xD4E5F3;
 console::fill_rect(x,y,w,32,title);app_icon(x+12,y+4,1,24);text(x+44,y+8,"Enoa Soubory",0x183A56,title);
 title_controls(x,y,w,Window::Files);
 text(x+16,y+46,"< Nahoru",0x175B91,APP_BG);text(x+120,y+46,"Obnovit",0x175B91,APP_BG);
 if(file_trash_view||file_temp_view){
    if(file_trash_view)text(x+224,y+46,"Obnovit",0x175B91,APP_BG);
    text(x+(file_trash_view?304:224),y+46,"Smazat",0x9E3D43,APP_BG);
    if(w>=600)text(x+400,y+46,file_trash_view?"Vysypat koš":"Vyčistit",0x9E3D43,APP_BG);
 }else if(w>=600){
    text(x+224,y+46,"+ Složka",0x175B91,APP_BG);text(x+328,y+46,"Kopírovat",0x175B91,APP_BG);text(x+440,y+46,"Vložit",0x175B91,APP_BG);
    text(x+520,y+46,"Do koše",0x9E3D43,APP_BG);
 }else text(x+224,y+46,"Do koše",0x9E3D43,APP_BG);
 round_rect(x+12,y+72,w-24,28,7,0xF9FCFF);
 char path[256];unsigned limit=(w-((!file_editing&&!file_preview[0]&&w>=600&&h>=242)?96:48))/8;if(limit>255)limit=255;unsigned k=0;for(;file_path[k]&&k<limit;k++)path[k]=file_path[k];path[k]=0;text(x+24,y+78,path,0x183A56,0xF9FCFF);
 if(side){
    round_rect(x+8,y+108,side-16,h-138,7,0xD7E8F7);
    scaled_text(x+20,y+116,"RYCHLÝ PŘÍSTUP",0x4C6881,1);
    for(unsigned i=0;i<files_place_count();i++){
        unsigned yy=y+PLACE_TOP+i*PLACE_H;
        const char* label=i==0?"Domov":i==1?"Počítač":i==2+profile::QUICK_COUNT?"Koš":i==3+profile::QUICK_COUNT?"Dočasné":i==4+profile::QUICK_COUNT?"Programy":i==5+profile::QUICK_COUNT?"ProgramData":profile::FOLDERS[i-2].label;
        round_rect(x+18,yy+5,13,13,3,i==3||i==4?0xD6A75F:0x4689BF);
        if(i==1)console::fill_rect(x+21,yy+8,7,5,0xD7E8F7);
        scaled_text(x+39,yy+5,label,0x25445E,1);
    }
    console::fill_rect(x+side,y+110,1,h-150,0xB8D3E8);
 }
 unsigned page=files_page();
 if(!file_editing&&!file_preview[0]&&w>=600&&h>=242)text(x+w-56,y+80,files_grid_active()?"Seznam":"Ikony",0x175B91,0xF9FCFF);
 if(file_editing){text(x+24,y+116,"Nazev slozky / Enter ulozit / Esc zrusit",0x4C6881,APP_BG);round_rect(x+20,y+148,w-40,36,6,0xFFFFFF);text(x+32,y+158,file_input,0x183A56,0xFFFFFF);}
 else if(file_preview[0]){
    unsigned row=0,col=0,columns=(w-48)/CW,lines=(h-148)/18;
    utf8::Decoder decoder;
    for(const char* p=file_preview;*p&&row<lines;p++){
        uint32_t cp;
        if(!decoder.feed(uint8_t(*p),cp))continue;
        if(cp=='\r')continue;
        if(cp=='\n'){row++;col=0;continue;}
        if(col>=columns){row++;col=0;}
        if(row>=lines)break;
        char encoded[5]{};utf8::encode(cp,encoded);
        text(x+24+col*CW,y+112+row*18,encoded,0x24465F,APP_BG);
        col++;
    }
 }
 else if(files_grid_active()){
    unsigned columns=files_grid_columns(),cell=(w-side)/columns;
    for(unsigned i=0;i<page&&file_offset+i<file_count;i++){
        unsigned n=file_offset+i,xx=x+side+(i%columns)*cell,yy=y+108+(i/columns)*92;
        round_rect(xx+4,yy+3,cell-8,86,8,n==file_selected?0xB3D8F5:0xF5FAFF);
        if(file_rows[n].dir&&!file_trash_view)app_icon(xx+(cell-48)/2,yy+8,1,48);
        else{
            unsigned fx=xx+(cell-32)/2;
            round_rect(fx,yy+8,32,44,4,0xC8DDEC);
            for(unsigned k=0;k<4;k++)console::fill_rect(fx+7,yy+18+k*7,18,2,0x53758E);
        }
        const char* label=file_rows[n].name;
        if(file_profile_home&&file_rows[n].dir)
            for(const auto& folder:profile::FOLDERS)if(!strcmp(label,folder.name)){label=folder.label;break;}
        char clipped[64]{};unsigned len=0,nchars=0,cap=(cell-16)/8;utf8::Decoder dec;
        for(const char* p=label;*p&&nchars<cap;p++){
            uint32_t cp;if(!dec.feed(uint8_t(*p),cp))continue;
            if(nchars+1==cap&&p[1]){clipped[len++]='.';++nchars;break;}
            char enc[5]{};unsigned bytes=utf8::encode(cp,enc);
            if(len+bytes>=sizeof(clipped))break;
            for(unsigned j=0;j<bytes;j++)clipped[len++]=enc[j];++nchars;
        }
        scaled_text(xx+(cell-nchars*8)/2,yy+62,clipped,0x183A56,1);
    }
 }
 else for(unsigned i=0;i<page&&file_offset+i<file_count;i++){
 unsigned n=file_offset+i,yy=y+108+i*28;uint32_t bg=n==file_selected?0xB3D8F5:APP_BG;
 round_rect(x+side+12,yy,w-side-24,27,5,bg);
 if(file_rows[n].dir&&!file_trash_view){round_rect(x+side+24,yy+5,10,7,2,0xD39B42);round_rect(x+side+24,yy+9,22,14,3,0xF1BC62);console::fill_rect(x+side+27,yy+12,16,1,0xFFE0A0);}
 else {round_rect(x+side+27,yy+3,15,21,2,0x175B91);for(unsigned line=0;line<3;line++)console::fill_rect(x+side+30,yy+8+line*4,9,1,0x375783);}
 const char* label=file_rows[n].name;
 if(file_profile_home && file_rows[n].dir)
    for(const auto& folder:profile::FOLDERS)if(!strcmp(label,folder.name)){label=folder.label;break;}
 char name[128]{};unsigned cap=(w-side-96)/8,used=0,glyphs=0;
 utf8::Decoder dec;
 for(const char* p=label;*p && glyphs<cap;p++){
    uint32_t cp;if(!dec.feed(uint8_t(*p),cp))continue;
    char encoded[5]{};unsigned bytes=utf8::encode(cp,encoded);
    if(used+bytes>=sizeof(name))break;
    for(unsigned i=0;i<bytes;i++)name[used++]=encoded[i];
    ++glyphs;
 }
 name[used]=0;text(x+side+56,yy+6,name,0x183A56,bg);
 }
 char status[96];unsigned cap=(w-32)/8;if(cap>95)cap=95;unsigned n=0;for(;file_message[n]&&n<cap;n++)status[n]=file_message[n];status[n]=0;
 text(x+16,y+h-24,status,0x4C6881,APP_BG);
}

} // namespace desk

namespace console {
using namespace desk;

unsigned picked_file(){return file_selected;}
void set_file_icon_view(bool enabled){file_icon_view=enabled;update_file_page();if(desktop)repaint();}
void show_files(const char* path,const FileRow* rows,unsigned count,unsigned selected,const char* preview,const char* message,const char* input,bool profile_home,bool trash_view,bool temp_view){
 auto copy=[](char* d,const char* src,unsigned cap){unsigned i=0;for(;src[i]&&i+1<cap;i++)d[i]=src[i];d[i]=0;};
 files_home=false;file_profile_home=profile_home;file_trash_view=trash_view;file_temp_view=temp_view;
 file_editing=input!=nullptr;copy(file_input,input?input:"",sizeof(file_input));
 copy(file_path,path,sizeof(file_path));copy(file_preview,preview,sizeof(file_preview));copy(file_message,message,sizeof(file_message));
 file_count=count>128?128:count;for(unsigned i=0;i<file_count;i++)file_rows[i]=rows[i];file_selected=selected;
 update_file_page();open_window(Window::Files);repaint();}
void show_files_home(const FilesHome& info){
    if(!desktop||modal())return;
    // Only replace the untouched factory placement on spacious screens.
    // User-moved, maximized or snapped windows keep their geometry.
    auto& place=placements[unsigned(Window::Files)];
    if(fb_w>=1200&&fb_h>=700&&!place.arranged()){
        auto n=place.normal;
        if(n.x==80&&n.y==24&&n.w==int(fb_w)-160&&n.h==int(fb_h)-int(PANEL_H)-72){
            int w=int(fb_w)*68/100,h=int(fb_h)*64/100;
            auto area=workspace();
            place.reset({(int(fb_w)-w)/2,area.y+(area.h-h)/2,w,h},area);
        }
    }
    home_info=info;files_home=true;open_window(Window::Files);repaint();
}
bool files_home_visible(){return active_overlay==Overlay::Files&&home_layout();}

} // namespace console
