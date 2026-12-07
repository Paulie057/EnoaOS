// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include <cassert>
#include <cstdio>
#include "../kernel/drivers/mouse.h"
int main(){mouse::Decoder d;mouse::Event e{};
assert(!d.feed(0,e));assert(!d.feed(9,e));assert(!d.feed(30,e));assert(d.feed(12,e));assert(e.dx==30&&e.dy==-12&&e.buttons==1);
assert(!d.feed(0x38,e));assert(!d.feed(254,e));assert(d.feed(253,e));assert(e.dx==-2&&e.dy==3);
assert(!d.feed(0x48,e));assert(!d.feed(1,e));assert(!d.feed(1,e));
assert(!d.feed(8,e));assert(!d.feed(0,e));assert(d.feed(0,e));assert(e.buttons==0);
puts("PASS: mouse packet sync, signed movement, buttons, overflow recovery");}
