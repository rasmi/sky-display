// RGB565 framebuffer and the drawing primitives the faces use.
// Everything here is plain C++ so it also builds on a desktop for previews.
#pragma once
#include <stdint.h>

namespace sky {

struct Rgb {
  uint8_t r = 0, g = 0, b = 0;
  constexpr Rgb() = default;
  constexpr Rgb(uint8_t r_, uint8_t g_, uint8_t b_) : r(r_), g(g_), b(b_) {}
};

inline constexpr uint16_t rgb565(int r, int g, int b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
inline constexpr uint16_t rgb565(Rgb c) { return rgb565(c.r, c.g, c.b); }
inline Rgb unpack565(uint16_t p) {
  int r = (p >> 11) & 31, g = (p >> 5) & 63, b = p & 31;
  return Rgb((uint8_t)((r << 3) | (r >> 2)), (uint8_t)((g << 2) | (g >> 4)), (uint8_t)((b << 3) | (b >> 2)));
}
Rgb scale(Rgb c, float k);
Rgb mix(Rgb a, Rgb b, float t);

struct Framebuffer {
  uint16_t *px = nullptr;
  int w = 0, h = 0;

  void clear(uint16_t c = 0);
  bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h; }
  void set(int x, int y, uint16_t c) {
    if (inside(x, y)) px[y * w + x] = c;
  }
  // Alpha-blend a colour over the pixel; alpha 0..255.
  void blend(int x, int y, Rgb c, int alpha);
  // Add light (saturating), used for glows and stars.
  void add(int x, int y, Rgb c, int amount);
  // Store a colour given in 0..1 floats (display-encoded) with ordered dithering,
  // so soft gradients do not band at 16-bit colour depth.
  void put_dither(int x, int y, float r, float g, float b);
};

// Anti-aliased filled disc. `soft` widens the edge for a glow-like dot.
void fill_circle(Framebuffer &fb, float cx, float cy, float r, Rgb c, int alpha = 255, float soft = 1.0f);
// Anti-aliased circle outline of the given width.
void stroke_circle(Framebuffer &fb, float cx, float cy, float r, float width, Rgb c, int alpha = 255);
// Anti-aliased line (Xiaolin Wu style, about one pixel wide).
void line(Framebuffer &fb, float x0, float y0, float x1, float y1, Rgb c, int alpha = 255);
// Radial background: colour inside a circle, black outside, with a soft edge.
void fill_disc_gradient(Framebuffer &fb, float cx, float cy, float r, Rgb centre, Rgb edge);
// Turn the frame into shades of red, for dark-adapted eyes.
void to_red(Framebuffer &fb);
// Copy src into dst moved by (dx, dy), filling uncovered pixels with black.
void copy_shifted(const Framebuffer &src, Framebuffer &dst, int dx, int dy);

}  // namespace sky
