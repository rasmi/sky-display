// Anti-aliased bitmap text (Inter, rasterised by tools/make_fonts.py),
// straight or bent along a circle for the round screen.
#pragma once
#include <stdint.h>

#include "gfx/fb.h"

namespace sky {

struct FontGlyph {
  uint16_t cp;      // Unicode code point
  uint8_t w, h;     // bitmap size
  int8_t xoff;      // left edge relative to the pen
  int8_t yoff;      // top edge relative to the baseline (negative is above)
  uint16_t adv16;   // advance in 1/16 pixel
  uint32_t off;     // offset of the 4-bit rows in bits[]
};

struct Font {
  const FontGlyph *glyphs;
  uint16_t count;
  const uint8_t *bits;
  uint8_t size, ascent, descent, cap;  // pixels; cap = height of capital letters
};

extern const Font FONT_S, FONT_M, FONT_L, FONT_XL;

enum class Align { Left, Center, Right };

int text_width(const Font &f, const char *utf8);
// Draw a line of text with its baseline at y.
void draw_text(Framebuffer &fb, const Font &f, int x, int y, const char *utf8, Rgb c, Align align = Align::Left,
               int alpha = 255);
// Draw text centred on angle_deg (0 = top, clockwise) along a circle whose radius is the
// baseline. On the bottom half pass bottom=true so the text reads upright.
void draw_text_arc(Framebuffer &fb, const Font &f, float cx, float cy, float radius, float angle_deg,
                   const char *utf8, Rgb c, bool bottom, int alpha = 255);
// Largest width of a horizontal chord at row y of a round screen of the given radius.
int chord_width(int y, int cx, int cy, int radius);

}  // namespace sky
