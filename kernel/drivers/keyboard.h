#pragma once

// PS/2 keyboard (IRQ1), scancode set 1, US layout.
namespace keyboard {
void init();
bool has_key();
char getchar();      // blocks (hlt) until a key is available
}
