#include "gfx/fb.h"

#include <math.h>
#include <string.h>

namespace sky {

namespace {
// 8x8 Bayer matrix, values 0..63.
const uint8_t kBayer[8][8] = {
    {0, 32, 8, 40, 2, 34, 10, 42},  {48, 16, 56, 24, 50, 18, 58, 26},
    {12, 44, 4, 36, 14, 46, 6, 38}, {60, 28, 52, 20, 62, 30, 54, 22},
    {3, 35, 11, 43, 1, 33, 9, 41},  {51, 19, 59, 27, 49, 17, 57, 25},
    {15, 47, 7, 39, 13, 45, 5, 37}, {63, 31, 55, 23, 61, 29, 53, 21},
};
inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
}  // namespace

Rgb scale(Rgb c, float k) {
  return Rgb((uint8_t)clampi((int)(c.r * k + 0.5f), 0, 255), (uint8_t)clampi((int)(c.g * k + 0.5f), 0, 255),
             (uint8_t)clampi((int)(c.b * k + 0.5f), 0, 255));
}

Rgb mix(Rgb a, Rgb b, float t) {
  t = clampf(t, 0, 1);
  return Rgb((uint8_t)(a.r + (b.r - a.r) * t + 0.5f), (uint8_t)(a.g + (b.g - a.g) * t + 0.5f),
             (uint8_t)(a.b + (b.b - a.b) * t + 0.5f));
}

void Framebuffer::clear(uint16_t c) {
  if (c == 0) {
    memset(px, 0, (size_t)w * h * 2);
  } else {
    for (int i = 0; i < w * h; i++) px[i] = c;
  }
}

void Framebuffer::blend(int x, int y, Rgb c, int alpha) {
  if (!inside(x, y) || alpha <= 0) return;
  if (alpha >= 255) {
    px[y * w + x] = rgb565(c);
    return;
  }
  Rgb d = unpack565(px[y * w + x]);
  int r = d.r + ((c.r - d.r) * alpha + 127) / 255;
  int g = d.g + ((c.g - d.g) * alpha + 127) / 255;
  int b = d.b + ((c.b - d.b) * alpha + 127) / 255;
  px[y * w + x] = rgb565(r, g, b);
}

void Framebuffer::add(int x, int y, Rgb c, int amount) {
  if (!inside(x, y) || amount <= 0) return;
  Rgb d = unpack565(px[y * w + x]);
  int r = clampi(d.r + (c.r * amount) / 255, 0, 255);
  int g = clampi(d.g + (c.g * amount) / 255, 0, 255);
  int b = clampi(d.b + (c.b * amount) / 255, 0, 255);
  px[y * w + x] = rgb565(r, g, b);
}

void Framebuffer::put_dither(int x, int y, float r, float g, float b) {
  if (!inside(x, y)) return;
  float t = (kBayer[y & 7][x & 7] + 0.5f) / 64.0f;
  int r5 = clampi((int)(clampf(r, 0, 1) * 31.0f + t), 0, 31);
  int g6 = clampi((int)(clampf(g, 0, 1) * 63.0f + t), 0, 63);
  int b5 = clampi((int)(clampf(b, 0, 1) * 31.0f + t), 0, 31);
  px[y * w + x] = (uint16_t)((r5 << 11) | (g6 << 5) | b5);
}

void fill_circle(Framebuffer &fb, float cx, float cy, float r, Rgb c, int alpha, float soft) {
  if (r <= 0) return;
  if (soft < 0.5f) soft = 0.5f;
  float outer = r + soft;
  int x0 = (int)floorf(cx - outer), x1 = (int)ceilf(cx + outer);
  int y0 = (int)floorf(cy - outer), y1 = (int)ceilf(cy + outer);
  for (int y = y0; y <= y1; y++) {
    for (int x = x0; x <= x1; x++) {
      float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
      float d = sqrtf(dx * dx + dy * dy);
      float cov = clampf((r + soft * 0.5f - d) / soft, 0, 1);
      if (cov > 0) fb.blend(x, y, c, (int)(alpha * cov + 0.5f));
    }
  }
}

void stroke_circle(Framebuffer &fb, float cx, float cy, float r, float width, Rgb c, int alpha) {
  float hw = width * 0.5f;
  float outer = r + hw + 1;
  int x0 = (int)floorf(cx - outer), x1 = (int)ceilf(cx + outer);
  int y0 = (int)floorf(cy - outer), y1 = (int)ceilf(cy + outer);
  float inner2 = (r - hw - 1) > 0 ? (r - hw - 1) * (r - hw - 1) : 0;
  for (int y = y0; y <= y1; y++) {
    for (int x = x0; x <= x1; x++) {
      float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
      float d2 = dx * dx + dy * dy;
      if (d2 < inner2) continue;
      float d = sqrtf(d2);
      float cov = clampf(hw + 0.5f - fabsf(d - r), 0, 1);
      if (cov > 0) fb.blend(x, y, c, (int)(alpha * cov + 0.5f));
    }
  }
}

void line(Framebuffer &fb, float x0, float y0, float x1, float y1, Rgb c, int alpha) {
  bool steep = fabsf(y1 - y0) > fabsf(x1 - x0);
  if (steep) {
    float t = x0; x0 = y0; y0 = t;
    t = x1; x1 = y1; y1 = t;
  }
  if (x0 > x1) {
    float t = x0; x0 = x1; x1 = t;
    t = y0; y0 = y1; y1 = t;
  }
  float dx = x1 - x0, dy = y1 - y0;
  float grad = dx == 0 ? 1 : dy / dx;
  float y = y0 + grad * (roundf(x0) - x0);
  for (int x = (int)roundf(x0); x <= (int)roundf(x1); x++) {
    int yi = (int)floorf(y);
    float f = y - yi;
    int a0 = (int)(alpha * (1 - f) + 0.5f), a1 = (int)(alpha * f + 0.5f);
    if (steep) {
      fb.blend(yi, x, c, a0);
      fb.blend(yi + 1, x, c, a1);
    } else {
      fb.blend(x, yi, c, a0);
      fb.blend(x, yi + 1, c, a1);
    }
    y += grad;
  }
}

void fill_disc_gradient(Framebuffer &fb, float cx, float cy, float r, Rgb centre, Rgb edge) {
  for (int y = 0; y < fb.h; y++) {
    for (int x = 0; x < fb.w; x++) {
      float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
      float d = sqrtf(dx * dx + dy * dy);
      if (d > r + 1) continue;
      float t = d / r;
      Rgb c = mix(centre, edge, t * t);
      float cov = clampf(r + 0.5f - d, 0, 1);
      float k = cov;
      fb.put_dither(x, y, c.r * k / 255.0f, c.g * k / 255.0f, c.b * k / 255.0f);
    }
  }
}

void to_red(Framebuffer &fb) {
  for (int i = 0; i < fb.w * fb.h; i++) {
    Rgb c = unpack565(fb.px[i]);
    int l = (c.r * 77 + c.g * 150 + c.b * 29) >> 8;
    fb.px[i] = rgb565(l, 0, 0);
  }
}

void copy_shifted(const Framebuffer &src, Framebuffer &dst, int dx, int dy) {
  for (int y = 0; y < dst.h; y++) {
    int sy = y - dy;
    uint16_t *row = dst.px + y * dst.w;
    if (sy < 0 || sy >= src.h) {
      memset(row, 0, dst.w * 2);
      continue;
    }
    const uint16_t *srow = src.px + sy * src.w;
    for (int x = 0; x < dst.w; x++) {
      int sx = x - dx;
      row[x] = (sx >= 0 && sx < src.w) ? srow[sx] : 0;
    }
  }
}

}  // namespace sky
