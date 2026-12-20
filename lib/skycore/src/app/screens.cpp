#include "app/screens.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "gfx/qr.h"
#include "gfx/text.h"

namespace sky {

namespace {
const int kCx = 233, kCy = 233;
const Rgb kTitle(235, 235, 240), kDim(150, 155, 170), kWarn(255, 190, 90);
}

void draw_setup_wifi(Framebuffer &fb, const char *ssid, const char *password, const char *problem) {
  fb.clear();
  char qr[128];
  snprintf(qr, sizeof qr, "WIFI:T:WPA;S:%s;P:%s;;", ssid, password);
  bool bad = problem && *problem;
  draw_text(fb, FONT_L, kCx, 100, bad ? problem : "Scan to set up", bad ? kWarn : kTitle, Align::Center);
  if (bad) draw_text(fb, FONT_S, kCx, 408, "Scan to try again", kTitle, Align::Center);
  draw_qr(fb, qr, kCx, kCy + 4, 190);
  char line[64];
  snprintf(line, sizeof line, "Wi-Fi %s", ssid);
  draw_text(fb, FONT_S, kCx, 362, line, kDim, Align::Center);
  snprintf(line, sizeof line, "Password %s", password);
  draw_text(fb, FONT_S, kCx, 384, line, kDim, Align::Center);
}

void draw_setup_link(Framebuffer &fb, const char *url, const char *host_name) {
  fb.clear();
  draw_text(fb, FONT_L, kCx, 100, "Open settings", kTitle, Align::Center);
  draw_qr(fb, url, kCx, kCy + 4, 190);
  draw_text(fb, FONT_M, kCx, 366, host_name, kTitle, Align::Center);
  const char *shown = strncmp(url, "http://", 7) == 0 ? url + 7 : url;
  draw_text(fb, FONT_S, kCx, 390, shown, kDim, Align::Center);
}

void draw_message(Framebuffer &fb, const char *title, const char *detail) {
  fb.clear();
  draw_text(fb, FONT_L, kCx, kCy, title, kTitle, Align::Center);
  if (detail && *detail) draw_text(fb, FONT_M, kCx, kCy + 36, detail, kDim, Align::Center);
}

void draw_progress(Framebuffer &fb, const char *title, float fraction, const char *detail) {
  fb.clear();
  draw_text(fb, FONT_L, kCx, kCy + 10, title, kTitle, Align::Center);
  if (detail && *detail) draw_text(fb, FONT_M, kCx, kCy + 46, detail, kDim, Align::Center);
  if (fraction > 1) fraction = 1;
  stroke_circle(fb, kCx, kCy, 200, 6, Rgb(40, 45, 60));
  // Arc from the top, clockwise.
  for (int i = 0; i < (int)(fraction * 720); i++) {
    float a = i / 720.0f * 6.2831853f;
    fill_circle(fb, kCx + 200 * sinf(a), kCy - 200 * cosf(a), 3, Rgb(200, 210, 255), 255, 1.0f);
  }
}

}  // namespace sky
