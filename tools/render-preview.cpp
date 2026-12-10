// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Render the actual framebuffer UI on the build host; this is not a VM screenshot.
#include <cstdio>
#include <vector>
#include <cstring>
#include "../kernel/drivers/console.h"
int main(int argc, char** argv) {
    if (argc < 2) return 2;
    constexpr unsigned W=1280,H=800;
    std::vector<uint32_t> pixels(W*H);
    enoa::Framebuffer fb{};
    fb.virt=(uint64_t)pixels.data(); fb.width=W; fb.height=H;
    fb.pitch=W*4; fb.bpp=32; fb.format=enoa::FB_BGRX;
    console::init(fb); console::set_desktop(true);
    if(argc>2){
        console::set_indicators("Offline","07:45 UTC");
        console::set_watermark("Aktivujte EnoaOS", "Edice Free - příkaz: license");
        console::set_status("EnoaOS Free | CZ", "RAM 32/512 MiB  |  heap 48 KiB");console::show_terminal(false);
        console::FileRow rows[4]{};const char* labels[]={"Dokumenty","Projekty","Stazene","README.txt"};
        for(unsigned i=0;i<4;i++){std::snprintf(rows[i].name,128,"%s",labels[i]);rows[i].dir=i<3;}
        if(std::strcmp(argv[2],"desktop")) console::show_files("/home/paulie",rows,4,1,"","Ctrl+O slozka | Ctrl+C kopie | Ctrl+V vlozit");
        if(argc>3)console::toggle_start();
    }else console::show_login("vyvojar",6,true,"Prihlaste se heslem");
    FILE* out=std::fopen(argv[1],"wb"); if (!out) return 1;
    std::fprintf(out,"P6\n%u %u\n255\n",W,H);
    for (uint32_t p:pixels) {
        const unsigned char rgb[]={ (unsigned char)(p>>16),(unsigned char)(p>>8),(unsigned char)p };
        if (std::fwrite(rgb,1,3,out)!=3) { std::fclose(out); return 1; }
    }
    return std::fclose(out) ? 1 : 0;
}
