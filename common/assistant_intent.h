// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include "utf8.h"

namespace assistant {
enum class Intent { Unknown, Help, Version, Memory, Network, Files, Settings, Studio, Project, Trash, Temp, Apps, CzechKeyboard, Yes, No };
inline char fold(uint32_t c){
    if(c>='A'&&c<='Z')return char(c+32);
    if(c<128)return char(c);
    switch(c){
    case 0xC1:case 0xE1:return 'a';case 0x10C:case 0x10D:return 'c';
    case 0x10E:case 0x10F:return 'd';case 0xC9:case 0xE9:case 0x11A:case 0x11B:return 'e';
    case 0xCD:case 0xED:return 'i';case 0x147:case 0x148:return 'n';
    case 0xD3:case 0xF3:return 'o';case 0x158:case 0x159:return 'r';
    case 0x160:case 0x161:return 's';case 0x164:case 0x165:return 't';
    case 0xDA:case 0xFA:case 0x16E:case 0x16F:return 'u';
    case 0xDD:case 0xFD:return 'y';case 0x17D:case 0x17E:return 'z';default:return '?';
    }
}
inline bool eq(const char* a,const char* b){while(*a&&*b&&*a==*b){++a;++b;}return !*a&&!*b;}
inline Intent classify(const char* request){
    char text[160]{};unsigned n=0;bool space=false;utf8::Decoder dec;
    for(;*request;request++){
        uint32_t cp;if(!dec.feed(uint8_t(*request),cp))continue;
        if(cp==' '||cp=='\t'){space=n!=0;continue;}
        if(cp=='?'||cp=='.'||cp=='!'){space=n!=0;continue;}
        char c=fold(cp);if(c<32)return Intent::Unknown;
        if(space){if(n>=sizeof(text)-1)return Intent::Unknown;text[n++]=' ';space=false;}
        if(n>=sizeof(text)-1)return Intent::Unknown;text[n++]=c;
    }
    auto is=[&](const char* s){return eq(text,s);};
    if(is("pomoc")||is("co umis")||is("help"))return Intent::Help;
    if(is("verze")||is("jakou mam verzi")||is("jaka je verze systemu"))return Intent::Version;
    if(is("pamet")||is("kolik mam pameti")||is("kolik mam volne pameti"))return Intent::Memory;
    if(is("sit")||is("stav site")||is("jsem online"))return Intent::Network;
    if(is("otevri soubory")||is("soubory"))return Intent::Files;
    if(is("otevri nastaveni")||is("nastaveni"))return Intent::Settings;
    if(is("otevri studio")||is("studio"))return Intent::Studio;
    if(is("projekt")||is("stav projektu")||is("posledni build")||is("jak dopadl build"))return Intent::Project;
    if(is("otevri kos")||is("kos"))return Intent::Trash;
    if(is("otevri temp")||is("temp"))return Intent::Temp;
    if(is("otevri programy")||is("programy"))return Intent::Apps;
    if(is("ceska klavesnice")||is("prepni klavesnici na cestinu"))return Intent::CzechKeyboard;
    if(is("ano"))return Intent::Yes;if(is("ne")||is("zrusit"))return Intent::No;
    return Intent::Unknown;
}
}
