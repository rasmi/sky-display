#include "platform/input.h"

#include <Arduino.h>

#include "platform/board.h"

namespace input {

namespace {
const uint32_t kLongPressMs = 5000;
const uint32_t kDebounceMs = 30;

volatile uint32_t g_touch_count = 0;
void IRAM_ATTR on_touch() { g_touch_count = g_touch_count + 1; }

bool g_down = false, g_long_sent = false;
uint32_t g_down_at = 0, g_changed_at = 0;
uint32_t g_last_touch = 0, g_touch_seen = 0, g_window_start = 0, g_window_count = 0;
bool g_touch_muted = false;
}  // namespace

void begin() {
  pinMode(board::BOOT_BUTTON, INPUT_PULLUP);
  pinMode(board::TOUCH_INT, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(board::TOUCH_INT), on_touch, FALLING);
}

Event poll() {
  uint32_t now = millis();
  bool down = digitalRead(board::BOOT_BUTTON) == LOW;
  if (down != g_down && now - g_changed_at > kDebounceMs) {
    g_changed_at = now;
    g_down = down;
    if (down) {
      g_down_at = now;
      g_long_sent = false;
    } else if (!g_long_sent) {
      return Event::Tap;
    }
  }
  if (g_down && !g_long_sent && now - g_down_at >= kLongPressMs) {
    g_long_sent = true;
    return Event::LongPress;
  }

  // Touch: the controller pulls its interrupt line low while a finger is down. Treat a burst
  // of pulses as one tap, and ignore the line entirely if it chatters constantly (for example
  // if the dome lens keeps the panel from reading touches cleanly).
  uint32_t count = g_touch_count;
  if (count != g_touch_seen) {
    uint32_t pulses = count - g_touch_seen;
    g_touch_seen = count;
    if (now - g_window_start > 10000) {
      g_window_start = now;
      g_window_count = 0;
    }
    g_window_count += pulses;
    g_touch_muted = g_window_count > 200;
    if (!g_touch_muted && now - g_last_touch > 600) {
      g_last_touch = now;
      return Event::Tap;
    }
    g_last_touch = now;
  }
  return Event::None;
}

bool holding() { return g_down && millis() - g_down_at > 1000; }

}  // namespace input
