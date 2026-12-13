// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

namespace fat32_geometry {
struct Geometry {
    uint32_t units=0,spc512=0,fat512=0,fats=0,clusters=0,root=0;
    uint64_t fat_start=0,data_start=0,fsinfo=0;
    bool writable=false;
};
inline unsigned le16(const uint8_t* p){return p[0]|unsigned(p[1])<<8;}
inline uint32_t le32(const uint8_t* p){return le16(p)|(uint32_t(le16(p+2))<<16);}
inline bool parse(const uint8_t* b,uint64_t sectors,unsigned native,Geometry& out){
    out={};
    if(!b||b[510]!=0x55||b[511]!=0xaa)return false;
    unsigned bps=le16(b+11),spc=b[13],reserved=le16(b+14),fats=b[16];
    if((bps!=512&&bps!=4096)||(native&&native!=512&&native!=4096)||
       (native==4096&&bps!=4096)||!spc||(spc&(spc-1))||
       uint64_t(bps)*spc>65536||!reserved||!fats||fats>2||
       le16(b+17)||le16(b+22)||le16(b+42))return false;
    unsigned units=bps/512;
    uint32_t fat=le32(b+36),root=le32(b+44),total=le32(b+32);
    if(!total)total=le16(b+19);
    uint64_t data=uint64_t(reserved)+uint64_t(fats)*fat;
    if(!fat||data>=total||uint64_t(total)*units>sectors)return false;
    uint64_t clusters=(total-data)/spc;
    if(!clusters||clusters>0x0ffffff5u||root<2||root>=clusters+2||
       (clusters+2)*4>uint64_t(fat)*bps||
       uint64_t(fat)*units>UINT32_MAX)return false;
    unsigned flags=le16(b+40),active=(flags&128)?flags&15:0;
    if(active>=fats)return false;
    unsigned info=le16(b+48);
    out={units,spc*units,fat*units,fats,uint32_t(clusters),root,
         (uint64_t(reserved)+uint64_t(active)*fat)*units,data*units,
         info&&info<reserved?uint64_t(info)*units:0,
         bps==512&&native!=4096&&!(flags&128)};
    return true;
}
}
