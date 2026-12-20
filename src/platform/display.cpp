#include "platform/display.h"

#include <Arduino.h>
#include <Arduino_GFX_Library.h>

#include "platform/board.h"

namespace display {

namespace {
Arduino_DataBus *g_bus = nullptr;
Arduino_CO5300 *g_gfx = nullptr;
int g_percent = -1;
bool g_on = true;
}  // namespace

bool begin() {
  pinMode(board::LCD_EN, OUTPUT);
  digitalWrite(board::LCD_EN, HIGH);
  delay(20);
  g_bus = new Arduino_ESP32QSPI(board::LCD_CS, board::LCD_SCLK, board::LCD_D0, board::LCD_D1, board::LCD_D2,
                                board::LCD_D3);
  g_gfx = new Arduino_CO5300(g_bus, board::LCD_RST, 0, board::kWidth, board::kHeight, board::kColOffset, 0, 0, 0);
  if (!g_gfx->begin()) return false;
  g_gfx->fillScreen(0);
  set_brightness(60);
  return true;
}

void push(const uint16_t *frame) {
  if (!g_gfx) return;
  g_gfx->draw16bitRGBBitmap(0, 0, const_cast<uint16_t *>(frame), board::kWidth, board::kHeight);
}

void set_brightness(int percent) {
  if (!g_gfx || percent == g_percent) return;
  g_percent = percent;
  if (percent <= 0) {
    if (g_on) g_gfx->displayOff();
    g_on = false;
    return;
  }
  if (!g_on) {
    g_gfx->displayOn();
    g_on = true;
  }
  // The panel's response is steep at the low end; square the curve so 20% looks like 20%.
  float f = percent / 100.0f;
  int v = (int)(f * f * 255.0f + 0.5f);
  g_gfx->setBrightness((uint8_t)(v < 4 ? 4 : (v > 255 ? 255 : v)));
}

}  // namespace display
