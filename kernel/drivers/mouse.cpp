// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "mouse.h"
#include "keyboard.h"
#include "../arch/x86_64/cpu.h"
#include "../arch/x86_64/apic.h"
#include "../arch/x86_64/idt.h"
#include "../lib/sync.h"
namespace {
mouse::Decoder decoder; mouse::Event queue[128]; unsigned head,tail;
bool wait(){for(unsigned i=0;i<100000;i++){uint8_t s=cpu::inb(0x64);if(s==0xff)return false;if(!(s&2))return true;cpu::io_wait();}return false;}
bool cmd(uint8_t b){if(!wait())return false;cpu::outb(0x64,b);return true;}
bool data(uint8_t b){if(!wait())return false;cpu::outb(0x60,b);return true;}
bool read(uint8_t& b,bool aux){
    for(unsigned i=0;i<100000;i++){
        uint8_t s=cpu::inb(0x64);if(s==0xff)return false;
        if(s&1){
            uint8_t v=cpu::inb(0x60);
            if(s&0xc0)continue;
            if(bool(s&0x20)==aux){b=v;return true;}
            // During an auxiliary command, preserve unrelated keyboard input.
            if(!(s&0x20))keyboard::inject_scancode(v);
        }else cpu::io_wait();
    }
    return false;
}
bool send(uint8_t b){uint8_t a;return cmd(0xD4)&&data(b)&&read(a,true)&&a==0xFA;}
void irq(InterruptFrame*){
    uint8_t s=cpu::inb(0x64);
    if(s!=0xff&&(s&0x21)==0x21){uint8_t b=cpu::inb(0x60);if(!(s&0xc0))mouse::receive(b);}
}
}
namespace mouse {
bool init(){IrqGuard g;uint8_t c;if(!cmd(0xA8)||!cmd(0x20)||!read(c,false))return false;
 if(!cmd(0x60)||!data((c|2)&~0x20)||!send(0xF6)||!send(0xF4))return false;
 idt::set_handler(44,irq);ioapic::route_isa_irq(12,44);return true;}
void push(const Event& e){IrqGuard g;unsigned next=(head+1)%128;if(next==tail)tail=(tail+1)%128;queue[head]=e;head=next;keyboard::wake_readers();}
void receive(uint8_t b){Event e;if(!decoder.feed(b,e))return;unsigned next=(head+1)%128;if(next==tail)tail=(tail+1)%128;queue[head]=e;head=next;keyboard::wake_readers();}
bool pending(){return head!=tail;}
bool poll(Event& e){IrqGuard g;if(head==tail)return false;e=queue[tail];tail=(tail+1)%128;return true;}
}
