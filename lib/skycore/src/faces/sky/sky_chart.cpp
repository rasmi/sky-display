#include <math.h>
#include <stdio.h>
#include <string.h>

#include "faces/moon/moon_render.h"
#include "faces/sky/sky_face.h"
#include "gfx/text.h"
#include "sky_data.h"

namespace sky {

namespace {

const float kCx = 233, kCy = 233;
// Horizon radius: smaller when the compass letters need the rim, otherwise the whole screen but
// for room for the pixel shift.
float g_horizon = 229;

struct Proj {
  float sinF, cosF;
  // Horizon-frame unit vector (x north, y west, z up) -> screen. False below the horizon.
  bool project(float hx, float hy, float hz, float &sx, float &sy) const {
    if (hz < -0.02f) return false;
    float rho = sqrtf(hx * hx + hy * hy);
    float zd = atan2f(rho, hz);                  // zenith distance, radians
    float r = g_horizon * zd / (float)(M_PI / 2);
    float ca = rho > 1e-6f ? hx / rho : 1, sa = rho > 1e-6f ? -hy / rho : 0;   // cos/sin azimuth
    float s = sa * cosF - ca * sinF;             // sin(A - F)
    float c = ca * cosF + sa * sinF;             // cos(A - F)
    sx = kCx + r * s;
    sy = kCy + r * c;
    return true;
  }
  bool project_altaz(double alt, double az, float &sx, float &sy) const {
    double a = alt * kDeg, z = az * kDeg;
    return project((float)(cos(a) * cos(z)), (float)(-cos(a) * sin(z)), (float)sin(a), sx, sy);
  }
};

Rgb star_colour(float bv) {
  struct Stop { float bv; Rgb c; };
  static const Stop stops[] = {{-0.3f, Rgb(160, 185, 255)}, {0.0f, Rgb(205, 220, 255)}, {0.4f, Rgb(255, 255, 255)},
                               {0.8f, Rgb(255, 238, 205)}, {1.2f, Rgb(255, 214, 165)}, {1.8f, Rgb(255, 190, 135)}};
  if (bv <= stops[0].bv) return stops[0].c;
  for (int i = 1; i < 6; i++) {
    if (bv <= stops[i].bv) return mix(stops[i - 1].c, stops[i].c, (bv - stops[i - 1].bv) / (stops[i].bv - stops[i - 1].bv));
  }
  return stops[5].c;
}

struct Rect { int x0, y0, x1, y1; };
struct Labels {
  Rect used[48];
  int n = 0;
  bool free(const Rect &r) const {
    for (int i = 0; i < n; i++)
      if (r.x0 < used[i].x1 && r.x1 > used[i].x0 && r.y0 < used[i].y1 && r.y1 > used[i].y0) return false;
    float dx = (r.x0 + r.x1) / 2.0f - kCx, dy = (r.y0 + r.y1) / 2.0f - kCy;
    return sqrtf(dx * dx + dy * dy) < g_horizon - 8;
  }
  void add(const Rect &r) { if (n < 48) used[n++] = r; }
  // Put a label beside a point, trying right, left, above and below.
  void place(Framebuffer &fb, const Font &f, float x, float y, float gap, const char *text, Rgb c, int alpha) {
    int w = text_width(f, text), h = f.cap;
    const float ox[4] = {gap, -gap - w, -w / 2.0f, -w / 2.0f};
    const float oy[4] = {h / 2.0f, h / 2.0f, -gap, gap + h};
    for (int k = 0; k < 4; k++) {
      int lx = (int)(x + ox[k]), ly = (int)(y + oy[k]);
      Rect r{lx - 2, ly - h - 2, lx + w + 2, ly + 3};
      if (free(r)) {
        draw_text(fb, f, lx, ly, text, c, Align::Left, alpha);
        add(r);
        return;
      }
    }
  }
};

float draw_chart_planet(Framebuffer &fb, astro_body_t b, time_t t, const Observer &obs, float sx, float sy, double mag);

}  // namespace

Rgb planet_colour(astro_body_t body) {
  switch (body) {
    case BODY_MERCURY: return Rgb(215, 205, 195);
    case BODY_VENUS: return Rgb(255, 244, 210);
    case BODY_MARS: return Rgb(255, 140, 90);
    case BODY_JUPITER: return Rgb(245, 225, 185);
    case BODY_SATURN: return Rgb(240, 210, 140);
    case BODY_URANUS: return Rgb(165, 225, 235);
    case BODY_NEPTUNE: return Rgb(130, 160, 255);
    case BODY_SUN: return Rgb(255, 230, 140);
    default: return Rgb(220, 220, 220);
  }
}

namespace {

// Pixel radius of each planet's disc on the chart.
float chart_radius(astro_body_t b) {
  switch (b) {
    case BODY_JUPITER: return 5.5f;
    case BODY_SATURN: return 3.6f;   // rings reach 2.3x
    case BODY_VENUS: return 4.6f;
    case BODY_MARS: return 3.6f;
    case BODY_MERCURY: return 3.0f;
    default: return 2.4f;            // Uranus, Neptune
  }
}

float draw_chart_planet(Framebuffer &fb, astro_body_t b, time_t t, const Observer &obs, float sx, float sy, double mag) {
  float r = chart_radius(b);
  double ang = atan2(kCx - sx, -(kCy - sy)) / kDeg;
  if (fabs(sx - kCx) + fabs(sy - kCy) < 1) ang = 0;
  SphereGeom g = rotate_screen(planet_geom(b, t, obs), ang);
  Rgb c = planet_colour(b);
  // A soft halo, stronger for brighter planets.
  int halo = (int)fmax(25.0, fmin(80.0, 45 - 12 * mag));
  fill_circle(fb, sx, sy, r * (b == BODY_SATURN ? 2.6f : 1.9f), c, halo, r * 1.4f);
  render_planet(fb, sx, sy, r, b, g, 1.6f);
  if (b == BODY_JUPITER) {
    // Galilean moons as faint points along the equator, one pixel per Jupiter radius.
    astro_jupiter_moons_t jm = Astronomy_JupiterMoons(to_astro(t));
    const double rj = 71492.0 / 149597870.7;
    const astro_state_vector_t *mv[4] = {&jm.io, &jm.europa, &jm.ganymede, &jm.callisto};
    for (int i = 0; i < 4; i++) {
      Vec3 p(mv[i]->x / rj, mv[i]->y / rj, mv[i]->z / rj);
      double x = dot(p, g.right), y = dot(p, g.up), z = dot(p, g.toward);
      if (z < 0 && fabs(x) < 1 && fabs(y) < 1) continue;   // behind Jupiter
      float px = sx + (float)(x * r * 0.75), py = sy - (float)(y * r * 0.75);
      if (fabsf(px - sx) < r + 1.5f && fabsf(py - sy) < r + 1.5f) continue;
      fill_circle(fb, px, py, 0.8f, Rgb(230, 230, 235), 190, 1.0f);
    }
  }
  return b == BODY_SATURN ? r * 2.3f : r;
}

}  // namespace

void draw_sky_chart(Framebuffer &fb, time_t t, const Observer &obs, const Settings &s, bool preview) {
  fb.clear();
  // The compass ring moves in by the edge margin, plus 2 px so the bottom letters stay on
  // screen at the farthest pixel shift. Without it the chart fills the screen.
  const int inset = s.sky_compass ? 2 + edge_margin_px(s) : 0;
  g_horizon = s.sky_compass ? 211 - inset : 229;
  Proj pj;
  pj.sinF = (float)sin(s.facing_az * kDeg);
  pj.cosF = (float)cos(s.facing_az * kDeg);

  // Background: tinted by twilight, black once the Sun is 18 deg down.
  BodyPos sun = body_pos(BODY_SUN, t, obs);
  float tw = (float)((sun.alt + 18.0) / 18.0);
  tw = tw < 0 ? 0 : (tw > 1 ? 1 : tw);
  Rgb centre = mix(Rgb(0, 0, 0), Rgb(18, 40, 92), tw * tw);
  Rgb edge = mix(Rgb(4, 7, 16), Rgb(40, 70, 130), tw * tw);
  // No outline at the horizon. Without the compass the sky tint runs past the screen edge, so
  // the chart has no visible rim; with it, the tinted disc ends at the horizon.
  fill_disc_gradient(fb, kCx, kCy, s.sky_compass ? g_horizon : 240, centre, edge);
  // Altitude rings at 30 and 60 degrees, very faint.
  stroke_circle(fb, kCx, kCy, g_horizon * 2 / 3.0f, 1.0f, Rgb(40, 50, 70), 90);
  stroke_circle(fb, kCx, kCy, g_horizon / 3.0f, 1.0f, Rgb(40, 50, 70), 90);

  Mat3 m = eqj_to_hor(t, obs);
  auto hor = [&](const int16_t *v, float &x, float &y, float &z) {
    float a = v[0] / 32767.0f, b = v[1] / 32767.0f, c = v[2] / 32767.0f;
    x = m.m[0][0] * a + m.m[0][1] * b + m.m[0][2] * c;
    y = m.m[1][0] * a + m.m[1][1] * b + m.m[1][2] * c;
    z = m.m[2][0] * a + m.m[2][1] * b + m.m[2][2] * c;
  };

  // Constellation lines.
  if (s.const_lines) {
    for (int i = 0; i < SKY_LINE_COUNT; i++) {
      float px = 0, py = 0;
      bool prev = false;
      for (int k = SKY_LINE_START[i]; k < SKY_LINE_START[i + 1]; k++) {
        float x, y, z, sx, sy;
        hor(SKY_LINE_POINTS[k], x, y, z);
        bool ok = z > 0.0f && pj.project(x, y, z, sx, sy);
        if (ok && prev) line(fb, px, py, sx, sy, Rgb(80, 110, 165), 120);
        prev = ok;
        px = sx; py = sy;
      }
    }
  }

  Labels labels;
  // Stars, faintest first so bright ones sit on top.
  const float lim = s.mag_limit;
  for (int i = SKY_STAR_COUNT - 1; i >= 0; i--) {
    const SkyStar &st = SKY_STARS[i];
    float mag = st.mag10 / 10.0f;
    if (mag > lim) continue;
    float x, y, z, sx, sy;
    hor(st.v, x, y, z);
    if (z <= 0 || !pj.project(x, y, z, sx, sy)) continue;
    float k = lim - mag;   // 0 at the limit
    float r = 0.45f + 0.36f * k;
    if (r > 3.6f) r = 3.6f;
    int alpha = (int)(110 + 40 * k);
    if (alpha > 255) alpha = 255;
    Rgb c = star_colour(st.bv20 / 20.0f);
    if (mag < 1.0f) fill_circle(fb, sx, sy, r + 3.0f, c, 40, 3.0f);   // soft glow on the brightest
    fill_circle(fb, sx, sy, r, c, alpha, 1.0f);
  }

  // Planets, Sun and Moon (positions of date, so no catalog rotation needed).
  const astro_body_t planets[] = {BODY_MERCURY, BODY_VENUS, BODY_MARS, BODY_JUPITER, BODY_SATURN, BODY_URANUS, BODY_NEPTUNE};
  struct Mark { float x, y, r; const char *name; Rgb c; };
  Mark marks[10];
  int nm = 0;
  for (astro_body_t b : planets) {
    BodyPos p = body_pos(b, t, obs);
    if (p.alt < 0) continue;
    if ((b == BODY_URANUS || b == BODY_NEPTUNE) && p.mag > lim) continue;
    float sx, sy;
    if (!pj.project_altaz(p.alt, p.az, sx, sy)) continue;
    Rgb c = planet_colour(b);
    // Each planet is a small lit disc in its own colours, much larger than life so it reads
    // without a label: Jupiter's belts and moons, Saturn's rings at their real tilt, the phase of
    // Venus. Zenith-up in the planet's frame points at the chart centre, as in the sky.
    float r = draw_chart_planet(fb, b, t, obs, sx, sy, p.mag);
    marks[nm++] = {sx, sy, r, body_name(b), c};
  }
  if (sun.alt > -1) {
    float sx, sy;
    if (pj.project_altaz(sun.alt, sun.az, sx, sy)) {
      fill_circle(fb, sx, sy, 16, planet_colour(BODY_SUN), 60, 10);
      fill_circle(fb, sx, sy, 7, planet_colour(BODY_SUN), 255, 1.2f);
      marks[nm++] = {sx, sy, 7, "Sun", planet_colour(BODY_SUN)};
    }
  }
  MoonInfo moon = moon_info(t, obs, false);
  if (moon.alt > -0.5) {
    float sx, sy;
    if (pj.project_altaz(moon.alt, moon.az, sx, sy)) {
      // Zenith up in the Moon's own frame should point at the chart centre.
      double ang = atan2(kCx - sx, -(kCy - sy)) / kDeg;   // clockwise from screen up
      if (fabs(sx - kCx) + fabs(sy - kCy) < 1) ang = 0;
      MoonStyle ms;
      ms.earthshine = s.earthshine / 100.0f;
      ms.relief = 0;
      ms.exposure = 1.1f;
      fill_circle(fb, sx, sy, 15, Rgb(200, 200, 190), 30, 8);
      render_moon(fb, sx, sy, 9.5f, moon, rotate_screen(moon_geom(moon, false), ang), ms);
      marks[nm++] = {sx, sy, 10, "Moon", Rgb(225, 225, 225)};
    }
  }
  for (int i = 0; i < nm; i++) labels.add({(int)(marks[i].x - marks[i].r), (int)(marks[i].y - marks[i].r),
                                           (int)(marks[i].x + marks[i].r), (int)(marks[i].y + marks[i].r)});
  const bool text = s.sky_labels;
  if (text)
    for (int i = 0; i < nm; i++) labels.place(fb, FONT_S, marks[i].x, marks[i].y, marks[i].r + 4, marks[i].name, marks[i].c, 235);

  if (text && s.star_names) {
    for (int i = 0; i < SKY_STAR_NAME_COUNT; i++) {
      const SkyStar &st = SKY_STARS[SKY_STAR_NAMES[i].star];
      float x, y, z, sx, sy;
      hor(st.v, x, y, z);
      if (z < 0.12f || !pj.project(x, y, z, sx, sy)) continue;
      labels.place(fb, FONT_S, sx, sy, 6, SKY_STAR_NAMES[i].name, Rgb(150, 160, 180), 150);
    }
  }
  if (text && s.const_names) {
    for (int i = 0; i < SKY_CONST_COUNT; i++) {
      if (SKY_CONSTS[i].rank > 1) continue;
      float x, y, z, sx, sy;
      hor(SKY_CONSTS[i].v, x, y, z);
      if (z < 0.2f || !pj.project(x, y, z, sx, sy)) continue;
      int w = text_width(FONT_S, SKY_CONSTS[i].name);
      Rect r{(int)sx - w / 2 - 2, (int)sy - FONT_S.cap - 2, (int)sx + w / 2 + 2, (int)sy + 3};
      if (!labels.free(r)) continue;
      labels.add(r);
      draw_text(fb, FONT_S, (int)sx, (int)sy, SKY_CONSTS[i].name, Rgb(110, 135, 185), Align::Center, 130);
    }
  }

  // Compass letters around the rim; the bottom of the circle is the direction the screen faces.
  const char *dirs[4] = {"N", "E", "S", "W"};
  if (s.sky_compass) {
  for (int i = 0; i < 4; i++) {
    double a = i * 90.0 - s.facing_az;    // azimuth relative to the facing direction
    double screen = fmod(180.0 - a + 720.0, 360.0);   // clockwise from the top of the screen
    bool bottom = screen > 90 && screen < 270;
    draw_text_arc(fb, FONT_M, kCx, kCy, (bottom ? 230 : 216) - inset, (float)screen, dirs[i],
                  i == 0 ? Rgb(255, 150, 130) : Rgb(170, 180, 200), bottom, 230);
  }
  for (int i = 0; i < 4; i++) {   // small ticks for NE, SE, SW, NW
    double a = 45 + i * 90.0 - s.facing_az;
    double screen = fmod(180.0 - a + 720.0, 360.0) * kDeg;
    float sx = (float)sin(screen), sy = (float)-cos(screen);
    line(fb, kCx + sx * (g_horizon + 5), kCy + sy * (g_horizon + 5), kCx + sx * (g_horizon + 11), kCy + sy * (g_horizon + 11),
         Rgb(110, 120, 140), 200);
  }
  }

  if (preview && text) {
    char tbuf[24], line_buf[48];
    fmt_time(tbuf, sizeof tbuf, t, s.clock24);
    snprintf(line_buf, sizeof line_buf, "Tonight at %s", tbuf);
    int w = text_width(FONT_S, line_buf);
    // A dark pill keeps the label readable over the chart.
    for (int y = (int)kCy + 150; y < (int)kCy + 172; y++)
      for (int x = (int)kCx - w / 2 - 10; x < (int)kCx + w / 2 + 10; x++) fb.blend(x, y, Rgb(0, 0, 0), 170);
    draw_text(fb, FONT_S, (int)kCx, (int)kCy + 166, line_buf, Rgb(200, 205, 220), Align::Center, 255);
  }
}

}  // namespace sky
