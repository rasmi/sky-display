// The display application: decides which face and view to show and draws it.
// Platform-independent; the firmware and the desktop preview both drive it.
#pragma once
#include <time.h>

#include "app/settings.h"
#include "astro/astro.h"
#include "faces/sky/sky_face.h"
#include "gfx/fb.h"

namespace sky {

enum class Face { Moon, Sky };

class App {
 public:
  // `frame` receives the finished picture; `scratch` keeps the rendered Moon between messages.
  void begin(Framebuffer frame, Framebuffer scratch);
  void set_settings(const Settings &s);
  const Settings &settings() const { return settings_; }

  // Draw if anything changed; returns true when `frame` holds a new picture.
  bool update(time_t now);

  // Remote-control actions (button, touch, web page).
  void next_view();
  void show_face(Face f, time_t now, int minutes = 10);   // temporary override
  void clear_override();
  // Force a full redraw on the next update (after another screen covered the face).
  void invalidate() { dirty_ = true; view_ = -1; moon_msg_ = -1; }

  Face face() const { return face_; }
  const char *view_name() const { return view_name_; }
  double sun_alt() const { return sun_alt_; }
  // Screen brightness for this moment, 0..100 (0 = off hours).
  int brightness(time_t now) const;
  // Small whole-image offset that wanders every few minutes to spread AMOLED wear.
  void pixel_shift(time_t now, int &dx, int &dy) const;
  // The Moon now (for status), whichever face is up.
  const MoonInfo &moon() const { return moon_at_ >= brief_at_ ? moon_ : brief_; }

 private:
  Face pick_face(time_t now) const;
  void refresh_moon(time_t now);
  void refresh_sky(time_t now);
  void draw_moon_face(time_t now);
  bool draw_sky_face(time_t now);

  Framebuffer frame_, scratch_;
  Settings settings_;
  Observer obs_;
  bool dirty_ = true;
  Face face_ = Face::Moon;
  Face override_face_ = Face::Moon;
  time_t override_until_ = 0;
  bool have_settings_ = false;
  bool highlights_stale_ = false;
  time_t sky_epoch_ = 0;    // when the sky face came up: its view cycle starts at the chart
  double sun_alt_ = 0;
  time_t sun_checked_ = 0;

  MoonInfo moon_;
  time_t moon_at_ = 0;
  bool moon_base_ok_ = false;
  int moon_msg_ = -1;
  MoonInfo brief_;          // kept up to date while the sky face is up, without the event searches
  time_t brief_at_ = 0;

  NightPlan plan_;
  time_t sky_at_ = 0;
  PlanetCard cards_[7];
  int ncards_ = 0;
  Highlight highlights_[6];
  int nhigh_ = 0;
  int view_ = -1;           // index into the view cycle
  int view_step_ = 0;       // manual advance offset
  time_t chart_drawn_ = 0;
  const char *view_name_ = "";
};

}  // namespace sky
