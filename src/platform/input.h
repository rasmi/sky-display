// The boot button (GPIO0) and taps reported by the touch controller.
#pragma once

namespace input {

enum class Event { None, Tap, LongPress };

void begin();
// Call often; returns at most one event per call.
Event poll();
// True while the button has been held long enough that releasing would not count as a tap.
bool holding();

}  // namespace input
