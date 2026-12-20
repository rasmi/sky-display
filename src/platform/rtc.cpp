#include "platform/rtc.h"

#include <Arduino.h>
#include <Wire.h>

#include "platform/board.h"

namespace rtc {

namespace {
uint8_t bcd2bin(uint8_t v) { return (v >> 4) * 10 + (v & 15); }
uint8_t bin2bcd(int v) { return (uint8_t)(((v / 10) << 4) | (v % 10)); }
bool g_present = false;
}  // namespace

bool begin() {
  Wire.beginTransmission(board::RTC_ADDR);
  g_present = Wire.endTransmission() == 0;
  if (g_present) {
    // Control/status 1: normal mode. Control/status 2: alarm and timer interrupts off,
    // so the shared interrupt line only signals touches.
    Wire.beginTransmission(board::RTC_ADDR);
    Wire.write(0x00);
    Wire.write(0x00);
    Wire.write(0x00);
    Wire.endTransmission();
  }
  return g_present;
}

time_t read() {
  if (!g_present) return 0;
  Wire.beginTransmission(board::RTC_ADDR);
  Wire.write(0x02);
  if (Wire.endTransmission(false) != 0) return 0;
  if (Wire.requestFrom(board::RTC_ADDR, 7) != 7) return 0;
  uint8_t r[7];
  for (int i = 0; i < 7; i++) r[i] = Wire.read();
  if (r[0] & 0x80) return 0;   // voltage-low flag: the time is not reliable
  struct tm t = {};
  t.tm_sec = bcd2bin(r[0] & 0x7F);
  t.tm_min = bcd2bin(r[1] & 0x7F);
  t.tm_hour = bcd2bin(r[2] & 0x3F);
  t.tm_mday = bcd2bin(r[3] & 0x3F);
  t.tm_mon = bcd2bin(r[5] & 0x1F) - 1;
  t.tm_year = bcd2bin(r[6]) + ((r[5] & 0x80) ? 200 : 100);
  // Interpret as UTC without touching the process TZ.
  int y = t.tm_year + 1900, m = t.tm_mon + 1;
  if (y < 2024 || m < 1 || m > 12) return 0;
  // Days from civil (Howard Hinnant's algorithm).
  y -= m <= 2;
  int era = y / 400, yoe = y - era * 400;
  int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + t.tm_mday - 1;
  int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  long days = era * 146097L + doe - 719468L;
  return (time_t)(days * 86400L + t.tm_hour * 3600L + t.tm_min * 60L + t.tm_sec);
}

void write(time_t utc) {
  if (!g_present) return;
  struct tm t;
  gmtime_r(&utc, &t);
  Wire.beginTransmission(board::RTC_ADDR);
  Wire.write(0x02);
  Wire.write(bin2bcd(t.tm_sec));
  Wire.write(bin2bcd(t.tm_min));
  Wire.write(bin2bcd(t.tm_hour));
  Wire.write(bin2bcd(t.tm_mday));
  Wire.write(bin2bcd(t.tm_wday));
  Wire.write(bin2bcd(t.tm_mon + 1) | (t.tm_year >= 200 ? 0x80 : 0));
  Wire.write(bin2bcd(t.tm_year % 100));
  Wire.endTransmission();
}

}  // namespace rtc
