// PCF8563 real-time clock, kept in UTC so the time survives reboots and Wi-Fi outages.
#pragma once
#include <time.h>

namespace rtc {

bool begin();
// Returns 0 when the clock has lost power or never been set.
time_t read();
void write(time_t utc);

}  // namespace rtc
