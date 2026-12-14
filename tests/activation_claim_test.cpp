// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../common/activation_claim.h"
#include <cassert>
#include <cstdio>

int main(){
    using namespace activation_claim;
    const uint8_t machine[16]={1,2,3};
    Token good{42,{1,2,3},2,1,1000,2000,1};
    auto ok=[&](Token t,uint64_t now=1500){return matches(t,42,1,2,machine,now);};
    assert(ok(good));
    assert(ok(good,700));assert(!ok(good,699));
    assert(ok(good,1999));assert(!ok(good,2000));
    Token bad=good;bad.license_id++;assert(!ok(bad));
    bad=good;bad.machine[15]=1;assert(!ok(bad));
    bad=good;bad.edition=3;assert(!ok(bad));
    bad=good;bad.seats=1;assert(!ok(bad));
    bad=good;bad.seats_used=0;assert(!ok(bad));
    bad=good;bad.seats_used=3;assert(!ok(bad));
    bad=good;bad.issued=0;assert(!ok(bad));
    bad=good;bad.valid_until=bad.issued;assert(!ok(bad));
    assert(!matches(good,42,0,2,machine,1500));
    assert(!matches(good,42,1,0,machine,1500));
    puts("PASS: verified activation claim binding and time/seat constraints");
}
