// The Sky face: an all-sky chart, a card for each planet up tonight, and highlights.
#pragma once
#include "app/settings.h"
#include "astro/astro.h"
#include "gfx/fb.h"

namespace sky {

// Which moment the chart shows: the sky now when it is dark, otherwise a preview of tonight.
struct NightPlan {
  time_t view = 0;      // moment to draw
  bool preview = false; // true when `view` is later tonight rather than now
  time_t dusk = 0;      // start of the observing window (Sun 6 deg down)
  time_t dawn = 0;      // end of the window
};
NightPlan plan_night(time_t now, const Observer &obs);

// Sun altitude 0 deg = day; the chart background tints with it.
void draw_sky_chart(Framebuffer &fb, time_t t, const Observer &obs, const Settings &s, bool preview);

struct PlanetCard {
  astro_body_t body = BODY_INVALID;
  BodyPos pos;              // at the plan's view time
  time_t rise = 0, set = 0; // next rise and set from the view time
  double best_alt = 0;      // highest altitude in the window
  time_t best_time = 0;
};
// Planets that climb at least 5 deg above the horizon during the night window, brightest first.
int planets_tonight(const NightPlan &plan, const Observer &obs, PlanetCard *out, int max);
void draw_planet_card(Framebuffer &fb, const PlanetCard &card, const NightPlan &plan, const Observer &obs,
                      const Settings &s);

enum class HighlightKind { LunarEclipse, Conjunction, Opposition, Elongation, Meteors };
struct Highlight {
  HighlightKind kind;
  astro_body_t a = BODY_INVALID, b = BODY_INVALID;
  time_t when = 0;
  double value = 0;          // separation or elongation in degrees, or meteors per hour
  char title[40] = "";
  char line1[64] = "";
  char line2[64] = "";
};
int find_highlights(const NightPlan &plan, const Observer &obs, const Settings &s, Highlight *out, int max);
void draw_highlight(Framebuffer &fb, const Highlight &h, const Observer &obs, const Settings &s);

// Planet colours, shared by the chart and the cards.
Rgb planet_colour(astro_body_t body);

}  // namespace sky
