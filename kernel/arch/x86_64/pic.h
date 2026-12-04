#pragma once
#include <stdint.h>

// Legacy 8259 PIC, remapped to vectors 32-47. (APIC comes later.)
namespace pic {
void init();
void eoi(uint8_t irq);
void mask(uint8_t irq);
void unmask(uint8_t irq);
bool is_spurious(uint8_t irq);
}

// 8254 PIT as the system tick.
namespace pit {
constexpr uint32_t HZ = 100;
void init();
uint64_t ticks();
void sleep_ms(uint64_t ms);
void set_second_hook(void (*fn)()); // called from IRQ context once per second
}
