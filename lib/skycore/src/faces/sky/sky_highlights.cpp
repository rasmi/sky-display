#include <math.h>
#include <stdio.h>
#include <string.h>

#include "faces/moon/moon_render.h"
#include "faces/sky/sky_face.h"
#include "gfx/text.h"

namespace sky {

namespace {
const int kCx = 233;

struct Shower {
  const char *name;
  int month, day;      // usual peak night (local date of the evening)
  int zhr;
  const char *radiant;
};
const Shower kShowers[] = {
    {"Quadrantids", 1, 3, 110, "Boötes"},  {"Lyrids", 4, 22, 18, "Lyra"},
    {"Eta Aquariids", 5, 5, 50, "Aquarius"}, {"Perseids", 8, 12, 100, "Perseus"},
    {"Orionids", 10, 21, 20, "Orion"},     {"Leonids", 11, 17, 15, "Leo"},
    {"Geminids", 12, 13, 150, "Gemini"},   {"Ursids", 12, 22, 10, "Ursa Minor"},
};

void add(Highlight *out, int &n, int max, const Highlight &h) {
  if (n < max) out[n++] = h;
}
}  // namespace

int find_highlights(const NightPlan &plan, const Observer &obs, const Settings &s, Highlight *out, int max) {
  int n = 0;
  char a[24], b[24];
  astro_time_t at = to_astro(plan.view);

  // Lunar eclipse during tonight's window, with the Moon up at the peak.
  astro_lunar_eclipse_t le = Astronomy_SearchLunarEclipse(Astronomy_AddDays(at, -0.6));
  if (le.status == ASTRO_SUCCESS) {
    time_t peak = from_astro(le.peak);
    if (peak > plan.dusk - 3600 && peak < plan.dawn + 3600 && body_pos(BODY_MOON, peak, obs).alt > 0) {
      Highlight h{HighlightKind::LunarEclipse};
      h.when = peak;
      const char *kind = le.kind == ECLIPSE_TOTAL ? "Total" : (le.kind == ECLIPSE_PARTIAL ? "Partial" : "Penumbral");
      snprintf(h.title, sizeof h.title, "%s lunar eclipse", kind);
      fmt_time(a, sizeof a, peak, s.clock24);
      snprintf(h.line1, sizeof h.line1, "Peak at %s", a);
      double half = le.sd_total > 0 ? le.sd_total : (le.sd_partial > 0 ? le.sd_partial : le.sd_penum);
      fmt_time(a, sizeof a, peak - (time_t)(half * 60), s.clock24);
      fmt_time(b, sizeof b, peak + (time_t)(half * 60), s.clock24);
      snprintf(h.line2, sizeof h.line2, "%s %s to %s", le.kind == ECLIPSE_TOTAL ? "Totality" : "Eclipse", a, b);
      add(out, n, max, h);
    }
  }

  // Close pairs at the view time.
  const astro_body_t bodies[] = {BODY_MOON, BODY_MERCURY, BODY_VENUS, BODY_MARS, BODY_JUPITER, BODY_SATURN};
  BodyPos pos[6];
  for (int i = 0; i < 6; i++) pos[i] = body_pos(bodies[i], plan.view, obs);
  for (int i = 0; i < 6; i++) {
    for (int j = i + 1; j < 6; j++) {
      if (pos[i].alt < 5 || pos[j].alt < 5) continue;
      double sep = separation_deg(pos[i], pos[j]);
      if (sep > (i == 0 ? 5.0 : 3.0)) continue;
      Highlight h{HighlightKind::Conjunction};
      h.a = bodies[i]; h.b = bodies[j]; h.value = sep; h.when = plan.view;
      snprintf(h.title, sizeof h.title, "Close pair");
      snprintf(h.line1, sizeof h.line1, "%s and %s", body_name(bodies[i]), body_name(bodies[j]));
      snprintf(h.line2, sizeof h.line2, "%.1f° apart, in the %s", sep, compass_name(pos[i].az));
      for (char *p = strstr(h.line2, "the ") + 4; *p; p++) if (*p >= 'A' && *p <= 'Z') *p += 32;
      add(out, n, max, h);
    }
  }

  // Oppositions within five days.
  const astro_body_t outer[] = {BODY_MARS, BODY_JUPITER, BODY_SATURN};
  for (astro_body_t body : outer) {
    astro_search_result_t r = Astronomy_SearchRelativeLongitude(body, 0, Astronomy_AddDays(at, -5));
    if (r.status != ASTRO_SUCCESS || r.time.ut > at.ut + 5) continue;
    Highlight h{HighlightKind::Opposition};
    h.a = body; h.when = from_astro(r.time);
    snprintf(h.title, sizeof h.title, "%s at opposition", body_name(body));
    fmt_day(a, sizeof a, h.when, s.clock24);
    snprintf(h.line1, sizeof h.line1, "%s", a);
    snprintf(h.line2, sizeof h.line2, "Up all night, at its brightest");
    add(out, n, max, h);
  }

  // Greatest elongations of Mercury and Venus within five days.
  const astro_body_t inner[] = {BODY_MERCURY, BODY_VENUS};
  for (astro_body_t body : inner) {
    astro_elongation_t e = Astronomy_SearchMaxElongation(body, Astronomy_AddDays(at, -5));
    if (e.status != ASTRO_SUCCESS || e.time.ut > at.ut + 5) continue;
    Highlight h{HighlightKind::Elongation};
    h.a = body; h.when = from_astro(e.time); h.value = e.elongation;
    snprintf(h.title, sizeof h.title, "%s far from the Sun", body_name(body));
    fmt_day(a, sizeof a, h.when, s.clock24);
    snprintf(h.line1, sizeof h.line1, "%.0f° from the Sun · %s", e.elongation, a);
    snprintf(h.line2, sizeof h.line2, "Look %s", e.visibility == VISIBLE_EVENING ? "west after sunset" : "east before sunrise");
    add(out, n, max, h);
  }

  // Meteor shower peaks, the night of the peak and the night either side.
  struct tm tv = local_tm(plan.view);
  for (const Shower &sh : kShowers) {
    struct tm pk = tv;
    pk.tm_mon = sh.month - 1; pk.tm_mday = sh.day; pk.tm_hour = 12; pk.tm_min = 0; pk.tm_sec = 0; pk.tm_isdst = -1;
    struct tm vv = tv;
    vv.tm_hour = 12; vv.tm_min = 0; vv.tm_sec = 0; vv.tm_isdst = -1;
    time_t tp = mktime(&pk), tvv = mktime(&vv);
    if (tv.tm_hour < 12) tvv -= 86400;   // after midnight still counts as the previous night
    double days = (double)(tvv - tp) / 86400.0;
    if (fabs(days) > 1.01) continue;
    Highlight h{HighlightKind::Meteors};
    h.when = tp; h.value = sh.zhr;
    snprintf(h.title, sizeof h.title, "%s", sh.name);
    snprintf(h.line1, sizeof h.line1, "%s · up to %d an hour",
             days < -0.5 ? "Peak tomorrow night" : (days > 0.5 ? "Peaked last night" : "Peak tonight"), sh.zhr);
    MoonInfo m = moon_info(plan.view, obs, false);
    snprintf(h.line2, sizeof h.line2, "From %s · Moon %d%% lit", sh.radiant, (int)lround(m.illum * 100));
    add(out, n, max, h);
  }
  return n;
}

void draw_highlight(Framebuffer &fb, const Highlight &h, const Observer &obs, const Settings &s) {
  fb.clear();
  // The heading and the two text rows move in by the card margin; the picture between shrinks.
  CardSqueeze sq(108, 330, s);
  const float k = sq.k;
  draw_text(fb, FONT_S, kCx, sq.yi(70), "TONIGHT", Rgb(140, 150, 175), Align::Center);
  draw_text(fb, FONT_L, kCx, sq.yi(108), h.title, Rgb(235, 235, 240), Align::Center);
  const float gy = sq.y(210);
  switch (h.kind) {
    case HighlightKind::LunarEclipse: {
      MoonInfo m = moon_info(h.when, obs, false);
      MoonStyle ms;
      ms.north_up = s.moon_north_up;
      render_moon(fb, kCx, gy, 72 * k, m, ms);
      break;
    }
    case HighlightKind::Conjunction: {
      BodyPos pa = body_pos(h.a, h.when, obs), pb = body_pos(h.b, h.when, obs);
      double mid_az = pa.az + remainder(pb.az - pa.az, 360.0) / 2, mid_alt = (pa.alt + pb.alt) / 2;
      double scale = fmin(150.0 / fmax(h.value, 0.1), 60.0) * k;   // pixels per degree
      const BodyPos *ps[2] = {&pa, &pb};
      for (int i = 0; i < 2; i++) {
        const BodyPos &p = *ps[i];
        float x = kCx + (float)(remainder(p.az - mid_az, 360.0) * cos(mid_alt * kDeg) * scale);
        float y = gy - (float)((p.alt - mid_alt) * scale);
        if (p.body == BODY_MOON) {
          MoonInfo m = moon_info(h.when, obs, false);
          float r = (float)fmax(8.0, fmin(40.0 * k, 0.26 * scale));
          MoonStyle ms;
          ms.relief = 0.5f;
          render_moon(fb, x, y, r, m, ms);
          draw_text(fb, FONT_S, (int)x, (int)(y + r + 20), "Moon", Rgb(200, 200, 205), Align::Center);
        } else {
          Rgb c = planet_colour(p.body);
          fill_circle(fb, x, y, 14, c, 50, 10);
          fill_circle(fb, x, y, 6, c, 255, 1.2f);
          draw_text(fb, FONT_S, (int)x, (int)y + 28, body_name(p.body), c, Align::Center);
        }
      }
      break;
    }
    case HighlightKind::Opposition:
    case HighlightKind::Elongation: {
      SphereGeom g = planet_geom(h.a, h.when, obs, true);
      render_planet(fb, kCx, gy, (h.a == BODY_SATURN ? 40 : 58) * k, h.a, g, 1.25f);
      break;
    }
    case HighlightKind::Meteors: {
      // A few streaks radiating from a point.
      const float ang[7] = {15, 70, 130, 175, 230, 280, 330};
      const float len[7] = {42, 30, 48, 34, 46, 38, 30};
      for (int i = 0; i < 7; i++) {
        float a = ang[i] * (float)kDeg, r0 = (22 + (i % 3) * 8.0f) * k, l = len[i] * k;
        float x0 = kCx + cosf(a) * r0, y0 = gy + sinf(a) * r0;
        float x1 = kCx + cosf(a) * (r0 + l), y1 = gy + sinf(a) * (r0 + l);
        // Bright head fading to a faint tail.
        for (int k = 0; k < 8; k++) {
          float t0 = k / 8.0f, t1 = (k + 1) / 8.0f;
          line(fb, x0 + (x1 - x0) * t0, y0 + (y1 - y0) * t0, x0 + (x1 - x0) * t1, y0 + (y1 - y0) * t1,
               Rgb(220, 230, 255), 40 + 26 * k);
        }
      }
      fill_circle(fb, kCx, gy, 3, Rgb(200, 210, 255), 200, 2);
      break;
    }
  }
  draw_text(fb, FONT_M, kCx, sq.yi(330), h.line1, Rgb(215, 218, 228), Align::Center);
  draw_text(fb, FONT_M, kCx, sq.yi(360), h.line2, Rgb(160, 165, 180), Align::Center);
}

}  // namespace sky
