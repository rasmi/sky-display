#include "faces/moon/moon_face.h"

#include <stdio.h>
#include <string.h>

#include "faces/moon/moon_render.h"
#include "gfx/text.h"

namespace sky {

namespace {
const int kCx = 233, kCy = 233;
}

float moon_face_radius(const MoonInfo &m, const Settings &s) {
  // With the text ring, the disc and the ring both move in by the edge margin.
  return s.moon_ring ? (float)(172.0 * 384400.0 / m.dist_km) - edge_margin_px(s) : full_disc_radius(s);
}

void draw_moon_base(Framebuffer &fb, const MoonInfo &m, const Settings &s) {
  fb.clear();
  MoonStyle st;
  st.north_up = s.moon_north_up;
  st.earthshine = s.earthshine / 100.0f;
  render_moon(fb, kCx, kCy, moon_face_radius(m, s), m, st);
}

int moon_messages(const MoonInfo &m, const Settings &s, char out[][64], int max) {
  int n = 0;
  char a[24], b[24];
  auto add = [&](const char *text) {
    if (n < max) snprintf(out[n++], 64, "%s", text);
  };
  char line[64];
  snprintf(line, sizeof line, "%s · %d%%", m.phase_name, (int)(m.illum * 100 + 0.5));
  add(line);
  if (m.alt > 0 && m.next_set) {
    fmt_time(b, sizeof b, m.next_set, s.clock24);
    snprintf(line, sizeof line, "Moon up now · sets %s", b);
    add(line);
  } else if (m.next_rise) {
    fmt_time(a, sizeof a, m.next_rise, s.clock24);
    if (m.next_set) {
      fmt_time(b, sizeof b, m.next_set, s.clock24);
      snprintf(line, sizeof line, "Rises %s · sets %s", a, b);
    } else {
      snprintf(line, sizeof line, "Moonrise %s", a);
    }
    add(line);
  }
  snprintf(line, sizeof line, "Moon age %.1f days", m.age_days);
  add(line);
  // Next full or new Moon, whichever comes first.
  bool full_first = m.next_full && (!m.next_new || m.next_full < m.next_new);
  time_t next = full_first ? m.next_full : m.next_new;
  if (next) {
    fmt_day(a, sizeof a, next, s.clock24);
    snprintf(line, sizeof line, "%s %s", full_first ? "Full Moon" : "New Moon", a);
    add(line);
  }
  int km = (int)(m.dist_km + 0.5);
  snprintf(line, sizeof line, "%d,%03d km away", km / 1000, km % 1000);
  add(line);
  return n;
}

void draw_moon_ring(Framebuffer &fb, const MoonInfo &m, const Settings &s, const char *text, int alpha) {
  (void)m;
  draw_text_arc(fb, FONT_M, kCx, kCy, 214 - edge_margin_px(s), 180, text, Rgb(200, 200, 205), true, alpha);
}

}  // namespace sky
