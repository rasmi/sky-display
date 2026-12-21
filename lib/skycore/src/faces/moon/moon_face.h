// The Moon face: the rendered Moon with a ring of text near the rim.
#pragma once
#include "app/settings.h"
#include "astro/astro.h"
#include "gfx/fb.h"

namespace sky {

// Disc radius in pixels. With the text ring the disc leaves room for it and grows a little
// at perigee; without it the Moon fills the screen. Both leave the edge margin.
float moon_face_radius(const MoonInfo &m, const Settings &s);
// Draw the Moon alone (no text) into a cleared frame.
void draw_moon_base(Framebuffer &fb, const MoonInfo &m, const Settings &s);
// The rotating info messages; returns how many were written.
int moon_messages(const MoonInfo &m, const Settings &s, char out[][64], int max);
// Draw message `text` on the ring below the Moon.
void draw_moon_ring(Framebuffer &fb, const MoonInfo &m, const Settings &s, const char *text, int alpha = 200);

}  // namespace sky
