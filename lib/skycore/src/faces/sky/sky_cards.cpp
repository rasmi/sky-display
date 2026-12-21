#include <math.h>
#include <stdio.h>
#include <string.h>

#include "faces/moon/moon_render.h"
#include "faces/sky/sky_face.h"
#include "gfx/text.h"

namespace sky {

namespace {
const int kCx = 233;

void fmt_mag(char *out, int n, double mag) {
  // Use a real minus sign; Inter has one.
  if (mag < 0) snprintf(out, n, "−%.1f", -mag); else snprintf(out, n, "%.1f", mag);
}

// Jupiter's four big moons as a line diagram under the planet.
void draw_jupiter_moons(Framebuffer &fb, time_t t, const Observer &obs, int cy) {
  SphereGeom g = planet_geom(BODY_JUPITER, t, obs, true);
  astro_jupiter_moons_t jm = Astronomy_JupiterMoons(to_astro(t));
  const double rj = 71492.0 / 149597870.7;   // Jupiter's radius in AU
  const astro_state_vector_t *mv[4] = {&jm.io, &jm.europa, &jm.ganymede, &jm.callisto};
  const char *names[4] = {"I", "E", "G", "C"};
  double xs[4], ys[4], zs[4], maxabs = 1;
  for (int i = 0; i < 4; i++) {
    Vec3 p(mv[i]->x / rj, mv[i]->y / rj, mv[i]->z / rj);
    xs[i] = dot(p, g.right);
    ys[i] = dot(p, g.up);
    zs[i] = dot(p, g.toward);
    maxabs = fmax(maxabs, fabs(xs[i]));
  }
  float scale = (float)fmin(150.0 / maxabs, 9.0);
  fill_circle(fb, kCx, cy, scale, planet_colour(BODY_JUPITER), 255, 1.2f);
  float label_x[4];
  int nlabels = 0;
  for (int i = 0; i < 4; i++) {
    float x = kCx + (float)(xs[i] * scale), y = cy - (float)(ys[i] * scale);
    bool hidden = zs[i] < 0 && fabs(xs[i]) < 1 && fabs(ys[i]) < 1;
    if (hidden) continue;
    fill_circle(fb, x, y, 2.6f, Rgb(235, 235, 240), 255, 1.0f);
    // Drop a label to a second row when it would touch another one.
    bool crowded = false;
    for (int k = 0; k < nlabels; k++) crowded |= fabsf(label_x[k] - x) < 14;
    label_x[nlabels++] = x;
    draw_text(fb, FONT_S, (int)x, cy + (crowded ? 38 : 22), names[i], Rgb(150, 155, 170), Align::Center, 220);
  }
}

}  // namespace

NightPlan plan_night(time_t now, const Observer &obs) {
  NightPlan p;
  BodyPos sun = body_pos(BODY_SUN, now, obs);
  bool morning = local_hour(now) < 12;
  if (sun.alt < -12 || (morning && sun.alt < 0)) {
    p.view = now;
    p.preview = false;
  } else {
    // Tonight at 9 PM local, or when it is properly dark if that is later.
    struct tm tmv = local_tm(now);
    tmv.tm_hour = 21; tmv.tm_min = 0; tmv.tm_sec = 0; tmv.tm_isdst = -1;
    time_t nine = mktime(&tmv);
    time_t dark = sun_crossing(now, obs, -12, false, 1.0);
    p.view = nine;
    if (dark && dark > p.view) p.view = dark;
    if (p.view < now) p.view = now;
    p.preview = true;
  }
  // Observing window: dusk (Sun 6 deg down) to dawn around the view time.
  BodyPos sv = body_pos(BODY_SUN, p.view, obs);
  if (sv.alt < -6) {
    p.dusk = p.view;
  } else {
    p.dusk = sun_crossing(p.view, obs, -6, false, 1.0);
    if (!p.dusk) p.dusk = p.view;
  }
  p.dawn = sun_crossing(p.dusk, obs, -6, true, 1.0);
  if (!p.dawn) p.dawn = p.dusk + 8 * 3600;
  return p;
}

int planets_tonight(const NightPlan &plan, const Observer &obs, PlanetCard *out, int max) {
  // Uranus and Neptune need binoculars, so they get no card.
  const astro_body_t planets[] = {BODY_MERCURY, BODY_VENUS, BODY_MARS, BODY_JUPITER, BODY_SATURN};
  int n = 0;
  time_t start = plan.preview ? plan.dusk : plan.view;
  for (astro_body_t b : planets) {
    double best = -90;
    time_t best_t = 0;
    for (time_t t = start; t <= plan.dawn; t += 1800) {
      BodyPos p = body_pos(b, t, obs);
      if (p.alt > best) { best = p.alt; best_t = t; }
    }
    if (best < 5) continue;
    PlanetCard c;
    c.body = b;
    c.pos = body_pos(b, plan.view, obs);
    c.best_alt = best;
    c.best_time = best_t;
    c.rise = next_rise(b, plan.view, obs, 1.0);
    c.set = next_set(b, plan.view, obs, 1.0);
    if (n < max) out[n++] = c;
  }
  // Brightest first.
  for (int i = 1; i < n; i++)
    for (int j = i; j > 0 && out[j].pos.mag < out[j - 1].pos.mag; j--) {
      PlanetCard tmp = out[j]; out[j] = out[j - 1]; out[j - 1] = tmp;
    }
  return n;
}

void draw_planet_card(Framebuffer &fb, const PlanetCard &c, const NightPlan &plan, const Observer &obs,
                      const Settings &s) {
  fb.clear();
  Rgb tint = planet_colour(c.body);
  int y = c.body == BODY_JUPITER ? 322 : 306;   // first text row
  // The title and the text rows move in by the card margin; the planet between them shrinks.
  // Jupiter's moon diagram (from y 250) moves with the text.
  CardSqueeze sq(82, c.body == BODY_JUPITER ? 250.0f : (float)y, s);
  draw_text(fb, FONT_L, kCx, sq.yi(82), body_name(c.body), mix(tint, Rgb(255, 255, 255), 0.4f), Align::Center);

  SphereGeom g = planet_geom(c.body, plan.view, obs, true);
  int disc_y = 185;
  if (c.body == BODY_SATURN) {
    render_planet(fb, kCx, sq.y(disc_y), 44 * sq.k, c.body, g, 1.25f);
  } else if (c.body == BODY_JUPITER) {
    render_planet(fb, kCx, sq.y(disc_y - 8), 58 * sq.k, c.body, g, 1.25f);
    draw_jupiter_moons(fb, plan.view, obs, sq.yi(262));
  } else {
    render_planet(fb, kCx, sq.y(disc_y), 66 * sq.k, c.body, g, 1.2f);
  }
  y = sq.yi((float)y);

  char a[24], b[24], l1[64], l2[64], l3[64], mag[16], dir[16];
  auto lower_dir = [&](double az) {
    snprintf(dir, sizeof dir, "%s", compass_name(az));
    for (char *p = dir; *p; p++) if (*p >= 'A' && *p <= 'Z') *p += 32;
    return dir;
  };
  l2[0] = 0;
  if (c.pos.alt > 0) {
    snprintf(l1, sizeof l1, "%d° high in the %s", (int)lround(c.pos.alt), lower_dir(c.pos.az));
    if (c.set) {
      fmt_time(b, sizeof b, c.set, s.clock24);
      snprintf(l2, sizeof l2, "Sets at %s", b);
    }
  } else if (c.rise) {
    fmt_time(a, sizeof a, c.rise, s.clock24);
    snprintf(l1, sizeof l1, "Rises at %s in the %s", a, lower_dir(body_pos(c.body, c.rise, obs).az));
    if (c.best_time) {
      fmt_time(b, sizeof b, c.best_time, s.clock24);
      snprintf(l2, sizeof l2, "Highest, %d°, at %s", (int)lround(c.best_alt), b);
    }
  } else {
    snprintf(l1, sizeof l1, "Low in the %s", lower_dir(c.pos.az));
  }
  fmt_mag(mag, sizeof mag, c.pos.mag);
  const char *cons = constellation_of(c.body, plan.view, obs);
  if (c.body == BODY_VENUS || c.body == BODY_MERCURY) {
    int lit = (int)lround(50 * (1 + cos(c.pos.phase_angle * kDeg)));
    snprintf(l3, sizeof l3, "Magnitude %s · %d%% lit", mag, lit);
  } else if (c.body == BODY_SATURN) {
    snprintf(l3, sizeof l3, "Magnitude %s · rings %.0f°", mag, fabs(c.pos.ring_tilt));
  } else {
    snprintf(l3, sizeof l3, "Magnitude %s · in %s", mag, cons);
  }
  Rgb text(215, 218, 228);
  draw_text(fb, FONT_M, kCx, y, l1, text, Align::Center);
  if (l2[0]) draw_text(fb, FONT_M, kCx, y + 30, l2, text, Align::Center);
  draw_text(fb, FONT_M, kCx, y + 60, l3, Rgb(160, 165, 180), Align::Center);
  if (plan.preview) {
    fmt_time(a, sizeof a, plan.view, s.clock24);
    snprintf(l1, sizeof l1, "Tonight at %s", a);
    draw_text(fb, FONT_S, kCx, y + 88, l1, Rgb(120, 125, 140), Align::Center);
  }
}

}  // namespace sky
