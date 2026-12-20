// The AMOLED panel: push whole 466x466 RGB565 frames and set brightness.
#pragma once
#include <stdint.h>

namespace display {

bool begin();
void push(const uint16_t *frame);
// 0..100 percent; 0 turns the panel off.
void set_brightness(int percent);

}  // namespace display
