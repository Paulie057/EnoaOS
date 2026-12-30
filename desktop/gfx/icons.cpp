// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
// Application icons.
#include "../internal.h"

namespace desk {

void app_icon(unsigned x,unsigned y,unsigned id,unsigned size){
    static constexpr uint32_t art[][64*64]={
#include "desktop-icons.inc"
    };
    for(unsigned dy=0;dy<size && y+dy<fb_h;++dy) {
        auto* line=line_ptr(y+dy);
        for(unsigned dx=0;dx<size && x+dx<fb_w;++dx) {
            uint32_t sample=art[id][(dy*64/size)*64+dx*64/size], alpha=sample>>24;
            if(alpha==255) line[x+dx]=px(sample&0xffffff);
            else if(alpha) line[x+dx]=px(mix(unpx(line[x+dx]),sample,alpha,255));
        }
    }
}

} // namespace desk
