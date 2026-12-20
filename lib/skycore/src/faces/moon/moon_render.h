// Per-pixel renderer for the Moon (NASA albedo and relief maps) and for planets.
#pragma once
#include "astro/astro.h"
#include "gfx/fb.h"

namespace sky {

struct MoonStyle {
  bool north_up = false;    // false: as it stands in the observer's sky
  float earthshine = 0.6f;  // 0..1
  float relief = 1.0f;      // terrain slope exaggeration
  float exposure = 1.0f;    // overall brightness multiplier
  bool eclipse = true;      // shade Earth's shadow during lunar eclipses
};

// Draw the Moon as a lit sphere centred at (cx, cy). Pixels outside the disc are untouched;
// the rim is blended over what is already in the framebuffer.
void render_moon(Framebuffer &fb, float cx, float cy, float radius, const MoonInfo &m, const MoonStyle &s);
// Same, with an explicit screen frame (used to turn the small Moon on the sky chart).
void render_moon(Framebuffer &fb, float cx, float cy, float radius, const MoonInfo &m, const SphereGeom &g,
                 const MoonStyle &s);
// Turn a frame clockwise on screen by angle_deg.
SphereGeom rotate_screen(const SphereGeom &g, double angle_deg);

// Draw a planet as a lit sphere, with Saturn's rings when body is BODY_SATURN.
// `radius` is the equatorial radius in pixels.
void render_planet(Framebuffer &fb, float cx, float cy, float radius, astro_body_t body, const SphereGeom &g,
                   float exposure = 1.0f);

}  // namespace sky
