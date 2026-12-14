// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

namespace activation_claim {
struct Token {
    uint64_t license_id;
    uint8_t machine[16];
    uint16_t seats,seats_used;
    uint32_t issued,valid_until;
    uint8_t edition;
};
// Call only AFTER cryptographic verification. Signature validity alone
// does not bind a token to the currently installed entitlement.
inline bool matches(const Token& t,uint64_t id,uint8_t edition,uint16_t seats,
                    const uint8_t (&machine)[16],uint64_t now){
    if(!id||t.license_id!=id||(edition!=1&&edition!=3)||t.edition!=edition||
       !seats||t.seats!=seats||!t.seats_used||t.seats_used>seats||
       !t.issued||t.valid_until<=t.issued||now>=t.valid_until||
       (t.issued>now&&uint64_t(t.issued)-now>300))return false;
    unsigned diff=0;
    for(unsigned i=0;i<16;i++)diff|=t.machine[i]^machine[i];
    return diff==0;
}
}
