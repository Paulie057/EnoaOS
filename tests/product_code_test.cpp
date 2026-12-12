// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../common/product_code.h"
#include <cassert>
#include <cstdio>
#include <cstring>

int main(){
    using namespace product_code;
    char raw[COMPACT+1],display[FORMATTED+1];
    constexpr char valid[]="0123-4567-89ab-cdef";
    assert(normalize(valid,sizeof valid-1,raw));
    assert(!strcmp(raw,"0123456789ABCDEF"));
    assert(format(raw,COMPACT,display));
    assert(!strcmp(display,"0123-4567-89AB-CDEF"));
    assert(format(display,FORMATTED,display));
    for(size_t n=0;n<FORMATTED;n++)if(n!=COMPACT){
        assert(!normalize(valid,n,raw));
        assert(raw[0]==0&&raw[COMPACT]==0);
    }
    assert(!normalize(nullptr,COMPACT,raw));
    assert(!normalize(valid,FORMATTED+1,raw));
    const char* invalid[]={"0123_4567-89AB-CDEF","0123-4567-89AB-CDEO",
        "0123-4567-89AB-CDEL","0123-4567-89AB-CDEI","0123-4567-89AB-CDEU",
        "0123-4567-89AB-CDE ","0123--567-89AB-CDEF","0123-4567-89AB-CDE/"};
    for(auto p:invalid){assert(!normalize(p,strlen(p),raw));assert(raw[0]==0);}
    char embedded[]="0123456789ABCDEF";embedded[5]=0;
    assert(!normalize(embedded,COMPACT,raw));
    for(unsigned i=0;i<32;i++){
        char sample[]="0123456789ABCDEF";sample[0]=ALPHABET[i];
        assert(normalize(sample,COMPACT,raw)&&raw[0]==ALPHABET[i]);
    }
    assert(!format("bad",3,display)&&display[0]==0);
    puts("PASS: bounded 16-symbol product-code syntax; no activation side effects");
}
