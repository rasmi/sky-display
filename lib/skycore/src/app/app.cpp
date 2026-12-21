#include "app/app.h"

#include <string.h>

#include "astro/tz.h"
#include "faces/moon/moon_face.h"

namespace sky {

void App::begin(Framebuffer frame, Framebuffer scratch) {
  frame_ = frame;
  scratch_ = scratch;
  dirty_ = true;
}

void App::set_settings(const Settings &s) {
  // Redo only what the change affects: a new place means new astronomy (seconds of work on the
  // device), while most other settings only need the current view redrawn, or nothing at all.
  const Settings old = settings_;
  bool first = !have_settings_;
  settings_ = s;
  have_settings_ = true;
  if (first || old.lat != s.lat || old.lon != s.lon || strcmp(old.tz_name, s.tz_name) != 0) {
    obs_.lat = s.lat;
    obs_.lon = s.lon;
    const char *tz = posix_tz_for(s.tz_name);
    set_timezone(tz ? tz : "UTC0");
    moon_at_ = 0;
    brief_at_ = 0;
    sky_at_ = 0;
    sun_checked_ = 0;
    dirty_ = true;
    return;
  }
  if (old.face_mode != s.face_mode || old.rotate_min != s.rotate_min) override_until_ = 0;   // the choice wins
  // The Moon is drawn smaller to leave room when the edge text is on.
  if (old.moon_north_up != s.moon_north_up || old.earthshine != s.earthshine || old.moon_ring != s.moon_ring ||
      old.edge_margin != s.edge_margin)
    moon_base_ok_ = false;
  if (old.clock24 != s.clock24 || old.mag_limit != s.mag_limit || old.moon_north_up != s.moon_north_up)
    highlights_stale_ = true;
  if (old.sky_cards != s.sky_cards) sky_epoch_ = 0;
  bool looks = old.face_mode != s.face_mode || old.rotate_min != s.rotate_min || old.red_mode != s.red_mode ||
               old.clock24 != s.clock24 || old.moon_north_up != s.moon_north_up || old.moon_ring != s.moon_ring ||
               old.earthshine != s.earthshine || old.facing_az != s.facing_az || old.mag_limit != s.mag_limit ||
               old.const_lines != s.const_lines || old.const_names != s.const_names ||
               old.star_names != s.star_names || old.sky_labels != s.sky_labels ||
               old.sky_compass != s.sky_compass || old.sky_cards != s.sky_cards || old.view_secs != s.view_secs ||
               old.edge_margin != s.edge_margin || old.card_margin != s.card_margin;
  if (looks) {
    dirty_ = true;
    view_ = -1;
    moon_msg_ = -1;
  }
}

Face App::pick_face(time_t now) const {
  if (override_until_ > now) return override_face_;
  switch (settings_.face_mode) {
    case FACE_MOON: return Face::Moon;
    case FACE_SKY: return Face::Sky;
    case FACE_ROTATE: {
      long period = (settings_.rotate_min ? settings_.rotate_min : 10) * 60L;
      return ((now / period) % 2) ? Face::Sky : Face::Moon;
    }
    default: {
      // Sky from about half an hour after sunset until sunrise.
      bool morning = local_hour(now) < 12;
      return (sun_alt_ < -5 || (morning && sun_alt_ < -0.833)) ? Face::Sky : Face::Moon;
    }
  }
}

void App::next_view() {
  view_step_++;
  dirty_ = true;
}

void App::show_face(Face f, time_t now, int minutes) {
  override_face_ = f;
  override_until_ = now + minutes * 60;
  dirty_ = true;
}

void App::clear_override() {
  override_until_ = 0;
  dirty_ = true;
}

int App::brightness(time_t now) const {
  const Settings &s = settings_;
  if (s.off_start >= 0 && s.off_end >= 0 && s.off_start != s.off_end) {
    int h = local_hour(now);
    bool off = s.off_start < s.off_end ? (h >= s.off_start && h < s.off_end) : (h >= s.off_start || h < s.off_end);
    if (off) return 0;
  }
  // Fade between day and night brightness while the Sun goes from 0 to 6 deg down.
  double t = sun_alt_ >= 0 ? 0 : (sun_alt_ <= -6 ? 1 : -sun_alt_ / 6);
  return (int)(s.bright_day + (s.bright_night - s.bright_day) * t + 0.5);
}

void App::pixel_shift(time_t now, int &dx, int &dy) const {
  // Walk a 5x5 grid of offsets (-4..4 px), one step every three minutes.
  static const int8_t order[25] = {12, 7, 2, 3, 8, 13, 18, 23, 22, 17, 16, 11, 6, 1, 0, 5, 10, 15, 20, 21, 24, 19, 14, 9, 4};
  int i = order[(now / 180) % 25];
  dx = (i % 5) * 2 - 4;
  dy = (i / 5) * 2 - 4;
}

void App::refresh_moon(time_t now) {
  moon_ = moon_info(now, obs_, true);
  moon_at_ = now;
  draw_moon_base(scratch_, moon_, settings_);
  moon_base_ok_ = true;
  moon_msg_ = -1;
}

void App::draw_moon_face(time_t now) {
  if (moon_at_ == 0 || now - moon_at_ >= 600 || now < moon_at_) {
    refresh_moon(now);
  } else if (!moon_base_ok_) {   // only the look changed: redraw, no new astronomy
    draw_moon_base(scratch_, moon_, settings_);
    moon_base_ok_ = true;
    moon_msg_ = -1;
  }
  char msgs[6][64];
  int n = settings_.moon_ring ? moon_messages(moon_, settings_, msgs, 6) : 0;
  int msg = n ? (int)((now / (settings_.view_secs ? settings_.view_secs : 25) + view_step_) % n) : -1;
  if (!dirty_ && msg == moon_msg_) return;
  memcpy(frame_.px, scratch_.px, (size_t)frame_.w * frame_.h * 2);
  if (msg >= 0) draw_moon_ring(frame_, moon_, settings_, msgs[msg]);
  moon_msg_ = msg;
  view_name_ = "moon";
  dirty_ = true;
}

void App::refresh_sky(time_t now) {
  plan_ = plan_night(now, obs_);
  ncards_ = planets_tonight(plan_, obs_, cards_, 7);
  nhigh_ = find_highlights(plan_, obs_, settings_, highlights_, 6);
  sky_at_ = now;
  view_ = -1;
}

bool App::draw_sky_face(time_t now) {
  if (sky_at_ == 0 || now - sky_at_ >= 600 || now < sky_at_) {
    refresh_sky(now);
  } else if (highlights_stale_) {
    nhigh_ = find_highlights(plan_, obs_, settings_, highlights_, 6);
  }
  highlights_stale_ = false;
  if (!plan_.preview) plan_.view = now;   // live chart follows the clock
  // Cycle: chart (two slots), then each planet card, then each highlight. It starts at the
  // chart whenever the sky face comes up.
  if (sky_epoch_ == 0 || now < sky_epoch_) {
    sky_epoch_ = now;
    view_step_ = 0;
  }
  int nviews = settings_.sky_cards ? 2 + ncards_ + nhigh_ : 1;
  long secs = settings_.view_secs ? settings_.view_secs : 25;
  int slot = (int)(((now - sky_epoch_) / secs + view_step_) % nviews);
  int view = slot < 2 ? 0 : slot - 1;
  bool changed = view != view_ || dirty_;
  if (view == 0) {
    if (!changed && !plan_.preview && now - chart_drawn_ < 60) return false;
    if (!changed && plan_.preview) return false;
    draw_sky_chart(frame_, plan_.preview ? plan_.view : now, obs_, settings_, plan_.preview);
    chart_drawn_ = now;
    view_name_ = "sky chart";
  } else if (view <= ncards_) {
    if (!changed) return false;
    draw_planet_card(frame_, cards_[view - 1], plan_, obs_, settings_);
    view_name_ = body_name(cards_[view - 1].body);
  } else {
    if (!changed) return false;
    draw_highlight(frame_, highlights_[view - 1 - ncards_], obs_, settings_);
    view_name_ = highlights_[view - 1 - ncards_].title;
  }
  view_ = view;
  return true;
}

bool App::update(time_t now) {
  if (sun_checked_ == 0 || now - sun_checked_ >= 60 || now < sun_checked_) {
    sun_alt_ = body_pos(BODY_SUN, now, obs_).alt;
    sun_checked_ = now;
  }
  Face f = pick_face(now);
  if (f != face_) {
    face_ = f;
    dirty_ = true;
    view_ = -1;
    moon_msg_ = -1;
    sky_epoch_ = 0;
  }
  bool drew = false;
  if (face_ == Face::Moon) {
    int before = moon_msg_;
    bool was_dirty = dirty_;
    draw_moon_face(now);
    drew = was_dirty || moon_msg_ != before || dirty_;
  } else {
    drew = draw_sky_face(now);
    time_t latest = moon_at_ > brief_at_ ? moon_at_ : brief_at_;
    if (latest == 0 || now - latest >= 600 || now < latest) {
      brief_ = moon_info(now, obs_, false);
      brief_at_ = now;
    }
  }
  if (drew) {
    bool red = settings_.red_mode == RED_ALWAYS || (settings_.red_mode == RED_AT_NIGHT && sun_alt_ < -6);
    if (red) to_red(frame_);
  }
  dirty_ = false;
  return drew;
}

}  // namespace sky
