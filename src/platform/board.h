// LilyGo T-Display S3 AMOLED 1.75" (panel H0175Y003AM, CO5300 driver) pin map.
#pragma once

namespace board {

constexpr int kWidth = 466, kHeight = 466;
constexpr int kColOffset = 6;

// QSPI display
constexpr int LCD_CS = 10, LCD_SCLK = 12, LCD_D0 = 11, LCD_D1 = 13, LCD_D2 = 14, LCD_D3 = 15;
constexpr int LCD_RST = 17;
constexpr int LCD_EN = 16;   // panel power, drive high

// I2C: CST9217 touch (0x5A) and PCF8563 RTC (0x51)
constexpr int I2C_SDA = 7, I2C_SCL = 6;
constexpr int TOUCH_INT = 9;   // shared with the RTC interrupt, which this firmware leaves off
constexpr int TOUCH_ADDR = 0x5A;
constexpr int RTC_ADDR = 0x51;

constexpr int BATTERY_ADC = 4;   // through a 1:2 divider
constexpr int BOOT_BUTTON = 0;

}  // namespace board
