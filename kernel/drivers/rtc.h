#pragma once
#include <stdint.h>

// CMOS real-time clock (UTC).
namespace rtc {
struct DateTime { uint16_t year; uint8_t month, day, hour, minute, second; };
DateTime now();
uint64_t unix_time();
uint64_t to_unix(const DateTime& t);
}
