// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../common/nvme_limits.h"
#include <cassert>
#include <cstdio>

int main(){
    using namespace nvme_limits;
    constexpr uint64_t nvm=1ULL<<37;
    assert(queue_depth(nvm|1)==2);
    assert(queue_depth(nvm|7)==8);
    assert(queue_depth(nvm|63)==64);
    assert(queue_depth(nvm|65535)==64);
    assert(!queue_depth(nvm)&&!queue_depth(63)&&!queue_depth(UINT64_MAX));
    assert(!queue_depth(nvm|63|(1ULL<<48)));
    assert(next(7,8)==0&&next(0,8)==1);
    assert(completion(1,1,7,1,1,8));
    assert(!completion(2,1,7,1,1,8));
    assert(!completion(1,0,7,1,1,8));
    assert(!completion(1,1,8,1,1,8));
    assert(max_bytes(0)==65536&&max_bytes(1)==8192&&max_bytes(3)==32768&&max_bytes(255)==65536);
    uint32_t block=0;uint64_t sectors=0;
    assert(namespace_geometry(100,0,0,0,9u<<16,block,sectors)&&block==512&&sectors==100);
    assert(namespace_geometry(100,1,1,0,12u<<16,block,sectors)&&block==4096&&sectors==800);
    assert(!namespace_geometry(UINT64_MAX,0,0,0,12u<<16,block,sectors));
    assert(!namespace_geometry(100,0,1,0,9u<<16,block,sectors));
    assert(!namespace_geometry(100,0,0x20,0,9u<<16,block,sectors));
    assert(!namespace_geometry(100,0,0,1,9u<<16,block,sectors));
    assert(!namespace_geometry(100,0,0,0,(9u<<16)|8,block,sectors));
    assert(!namespace_geometry(100,0,0,0,255u<<16,block,sectors));
    auto c=chunk(7,UINT32_MAX,4096,65536);
    assert(c.skip==7&&c.blocks==16&&c.sectors==121);
    c=chunk(7,2,4096,65536);assert(c.skip==7&&c.blocks==2&&c.sectors==2);
    c=chunk(0,UINT32_MAX,512,8192);assert(c.blocks==16&&c.sectors==16);
    assert(!chunk(0,1,4096,512).sectors);
    assert(!chunk(0,0,512,65536).sectors);
    puts("PASS: NVMe negotiated queue depth, completion identity, geometry and bounded transfer arithmetic");
}
