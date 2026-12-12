// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stddef.h>

namespace product_code {
// Syntax only. A correctly formatted code grants no entitlement.
// 16 uniformly random Base32 symbols = 80 bits. Hyphens are display-only.
constexpr char ALPHABET[]="0123456789ABCDEFGHJKMNPQRSTVWXYZ";
constexpr size_t COMPACT=16, FORMATTED=19;
inline char symbol(char c){
    if(c>='a'&&c<='z')c=char(c-'a'+'A');
    for(size_t i=0;i<32;i++)if(c==ALPHABET[i])return c;
    return 0;
}
// Accept exactly XXXX-XXXX-XXXX-XXXX or sixteen contiguous symbols.
// Explicit length prevents an unbounded scan of untrusted input.
// No whitespace, aliases, Unicode lookalikes or legacy license conversion.
inline bool normalize(const char* text,size_t len,char (&out)[COMPACT+1]){
    char canonical[COMPACT+1]{};
    bool ok=text&&(len==COMPACT||len==FORMATTED);
    size_t n=0;
    for(size_t i=0;ok&&i<len;i++){
        if(len==FORMATTED&&(i==4||i==9||i==14)){
            if(text[i]!='-')ok=false;
            continue;
        }
        char c=symbol(text[i]);
        if(!c||n>=COMPACT){ok=false;break;}
        canonical[n++]=c;
    }
    ok=ok&&n==COMPACT;
    for(size_t i=0;i<=COMPACT;i++)out[i]=ok?canonical[i]:0;
    return ok;
}
inline bool format(const char* text,size_t len,char (&out)[FORMATTED+1]){
    char raw[COMPACT+1]{};
    bool ok=normalize(text,len,raw);
    size_t n=0;
    for(size_t i=0;i<FORMATTED;i++)
        out[i]=!ok?0:(i==4||i==9||i==14?'-':raw[n++]);
    out[FORMATTED]=0;
    return ok;
}
}
