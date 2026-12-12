// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

namespace nvme_limits {
constexpr uint32_t MAX_DEPTH=64, MAX_TRANSFER=65536;
inline uint32_t queue_depth(uint64_t cap){
    // One outstanding command requires at least two entries. MQES is zero-based.
    if(cap==UINT64_MAX||!(cap&(1ULL<<37))||((cap>>48)&15))return 0;
    uint32_t n=uint32_t(cap&0xffff)+1;
    return n<2?0:n>MAX_DEPTH?MAX_DEPTH:n;
}
inline uint32_t next(uint32_t pos,uint32_t depth){return pos+1==depth?0:pos+1;}
inline bool completion(uint16_t cid,uint16_t sqid,uint16_t head,uint16_t expected_cid,
                       uint16_t expected_sqid,uint32_t depth){
    return cid==expected_cid&&sqid==expected_sqid&&head<depth;
}
inline uint32_t max_bytes(uint8_t mdts){
    return mdts&&mdts<4?4096u<<mdts:MAX_TRANSFER;
}
inline bool namespace_geometry(uint64_t blocks,uint8_t nlbaf,uint8_t flbas,uint8_t dps,
                               uint32_t lbaf,uint32_t& block,uint64_t& sectors){
    block=0;sectors=0;
    uint8_t fmt=flbas&15;
    uint32_t shift=(lbaf>>16)&255;
    // Legacy 16-format identify layout only; no metadata/protection information.
    if(!blocks||(flbas&0xe0)||fmt>nlbaf||(dps&7)||(lbaf&0xffff)||shift<9||shift>12)return false;
    uint32_t size=1u<<shift,per=size/512;
    if(blocks>UINT64_MAX/per)return false;
    block=size;sectors=blocks*per;return true;
}
struct Chunk{uint32_t skip=0,blocks=0,sectors=0;};
inline Chunk chunk(uint64_t lba,uint32_t remaining,uint32_t block,uint32_t limit){
    if(!remaining||block<512||block>4096||(block&(block-1))||limit<block||limit>MAX_TRANSFER)return {};
    uint32_t per=block/512,skip=uint32_t(lba%per),max_blocks=limit/block;
    // Wide arithmetic: caller count can be UINT32_MAX.
    uint64_t wanted=(uint64_t(skip)+remaining+per-1)/per;
    uint32_t blocks=wanted>max_blocks?max_blocks:uint32_t(wanted);
    uint32_t sectors=blocks*per-skip;
    if(sectors>remaining)sectors=remaining;
    return {skip,blocks,sectors};
}
}
