#include "gfx/text.h"

#include <math.h>

namespace sky {

namespace {

uint32_t next_cp(const char *&s) {
  const unsigned char *p = (const unsigned char *)s;
  uint32_t cp;
  int n;
  if (p[0] < 0x80) {
    cp = p[0];
    n = 1;
  } else if ((p[0] & 0xE0) == 0xC0 && p[1]) {
    cp = ((p[0] & 0x1F) << 6) | (p[1] & 0x3F);
    n = 2;
  } else if ((p[0] & 0xF0) == 0xE0 && p[1] && p[2]) {
    cp = ((p[0] & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F);
    n = 3;
  } else {
    cp = '?';
    n = 1;
    while (n < 4 && p[n] && (p[n] & 0xC0) == 0x80) n++;
  }
  s += n;
  return cp;
}

const FontGlyph *find(const Font &f, uint32_t cp) {
  int lo = 0, hi = f.count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    if (f.glyphs[mid].cp == cp) return &f.glyphs[mid];
    if (f.glyphs[mid].cp < cp) lo = mid + 1; else hi = mid - 1;
  }
  if (cp == 0x2009 || cp == 0x00A0 || cp == 0x202F) return find(f, ' ');
  return cp == '?' ? nullptr : find(f, '?');
}

inline int glyph_alpha(const Font &f, const FontGlyph &g, int x, int y) {
  if (x < 0 || y < 0 || x >= g.w || y >= g.h) return 0;
  uint8_t b = f.bits[g.off + y * ((g.w + 1) / 2) + x / 2];
  return (x & 1) ? (b & 15) : (b >> 4);
}

}  // namespace

int text_width(const Font &f, const char *s) {
  int adv = 0;
  while (*s) {
    const FontGlyph *g = find(f, next_cp(s));
    if (g) adv += g->adv16;
  }
  return (adv + 8) / 16;
}

void draw_text(Framebuffer &fb, const Font &f, int x, int y, const char *s, Rgb c, Align align, int alpha) {
  if (align != Align::Left) {
    int w = text_width(f, s);
    x -= align == Align::Center ? w / 2 : w;
  }
  int pen16 = x * 16;
  while (*s) {
    const FontGlyph *g = find(f, next_cp(s));
    if (!g) continue;
    int gx = (pen16 + 8) / 16 + g->xoff, gy = y + g->yoff;
    for (int yy = 0; yy < g->h; yy++) {
      for (int xx = 0; xx < g->w; xx++) {
        int a = glyph_alpha(f, *g, xx, yy);
        if (a) fb.blend(gx + xx, gy + yy, c, a * alpha / 15);
      }
    }
    pen16 += g->adv16;
  }
}

void draw_text_arc(Framebuffer &fb, const Font &f, float cx, float cy, float radius, float angle_deg,
                   const char *s, Rgb c, bool bottom, int alpha) {
  float total = text_width(f, s) / radius;              // radians spanned
  float dir = bottom ? -1.0f : 1.0f;                    // reading direction in angle
  float theta = angle_deg * (float)(M_PI / 180.0) - dir * total * 0.5f;
  while (*s) {
    const FontGlyph *g = find(f, next_cp(s));
    if (!g) continue;
    float adv = g->adv16 / 16.0f;
    float tc = theta + dir * (adv * 0.5f) / radius;     // glyph centre angle
    float ox = sinf(tc), oy = -cosf(tc);                // outward unit vector
    float ux = bottom ? -ox : ox, uy = bottom ? -oy : oy;   // glyph "up"
    float tx = -uy, ty = ux;                            // reading direction (up rotated clockwise)
    float px = cx + ox * radius - tx * adv * 0.5f;      // pen origin on the baseline
    float py = cy + oy * radius - ty * adv * 0.5f;
    if (g->w && g->h) {
      // Bounding box of the rotated glyph rectangle.
      float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f;
      for (int k = 0; k < 4; k++) {
        float u = g->xoff + ((k & 1) ? g->w : 0), v = g->yoff + ((k & 2) ? g->h : 0);
        float sx = px + u * tx - v * ux, sy = py + u * ty - v * uy;
        minx = fminf(minx, sx); maxx = fmaxf(maxx, sx);
        miny = fminf(miny, sy); maxy = fmaxf(maxy, sy);
      }
      for (int y = (int)floorf(miny) - 1; y <= (int)ceilf(maxy) + 1; y++) {
        for (int x = (int)floorf(minx) - 1; x <= (int)ceilf(maxx) + 1; x++) {
          float dx = x + 0.5f - px, dy = y + 0.5f - py;
          float u = dx * tx + dy * ty - g->xoff - 0.5f;
          float v = -(dx * ux + dy * uy) - g->yoff - 0.5f;
          int iu = (int)floorf(u), iv = (int)floorf(v);
          float fu = u - iu, fv = v - iv;
          float a = glyph_alpha(f, *g, iu, iv) * (1 - fu) * (1 - fv) + glyph_alpha(f, *g, iu + 1, iv) * fu * (1 - fv) +
                    glyph_alpha(f, *g, iu, iv + 1) * (1 - fu) * fv + glyph_alpha(f, *g, iu + 1, iv + 1) * fu * fv;
          if (a > 0.05f) fb.blend(x, y, c, (int)(a * alpha / 15.0f + 0.5f));
        }
      }
    }
    theta += dir * adv / radius;
  }
}

int chord_width(int y, int cx, int cy, int radius) {
  float d = (float)(y - cy);
  if (fabsf(d) >= radius) return 0;
  return (int)(2 * sqrtf((float)radius * radius - d * d));
}

// The generated font tables live in this namespace.
#include "fonts.h"

}  // namespace sky
