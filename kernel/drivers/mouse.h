// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>
namespace mouse {
struct Event { int dx,dy; uint8_t buttons; };
class Decoder { uint8_t p[3]{}; unsigned n=0;
public: bool feed(uint8_t b,Event& e) {
 if(!n&&!(b&8))return false;p[n++]=b;if(n<3)return false;n=0;
 if(p[0]&0xC0)return false;
 e={int(p[1])-((p[0]&16)?256:0),-(int(p[2])-((p[0]&32)?256:0)),uint8_t(p[0]&7)};return true;
}};
bool init(); void receive(uint8_t); bool pending(); bool poll(Event&);
void push(const Event& e);   // relative motion from another device (USB); dy > 0 = down
}
