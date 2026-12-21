// Desktop preview: renders every screen of the firmware to PNG files, so the faces
// can be checked and tuned without the hardware.
//
//   make -C tools/preview
//   tools/preview/build/preview --time 2026-12-20T22:00:00Z
//        --lat 40.71 --lon -74.01 --tz America/New_York --out preview-out
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include <string>
#include <vector>

#include "app/app.h"
#include "app/screens.h"
#include "astro/tz.h"
#include "core/assets.h"
#include "faces/moon/moon_face.h"
#include "faces/sky/sky_face.h"
#include "png_writer.h"

using namespace sky;

namespace {

const int W = 466, H = 466;
std::string g_out = "preview-out";

std::vector<uint8_t> load(const std::string &path) {
  std::vector<uint8_t> v;
  FILE *f = fopen(path.c_str(), "rb");
  if (!f) {
    fprintf(stderr, "cannot open %s (run from the repository root or pass --root)\n", path.c_str());
    exit(1);
  }
  fseek(f, 0, SEEK_END);
  v.resize(ftell(f));
  fseek(f, 0, SEEK_SET);
  if (fread(v.data(), 1, v.size(), f) != v.size()) exit(1);
  fclose(f);
  return v;
}

// Save with the area outside the round panel greyed, as the screen will show it.
void save(const Framebuffer &fb, const char *name) {
  std::vector<uint8_t> rgb(W * H * 3);
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W; x++) {
      Rgb c = unpack565(fb.px[y * W + x]);
      float dx = x + 0.5f - W / 2.0f, dy = y + 0.5f - H / 2.0f;
      if (dx * dx + dy * dy > (W / 2.0f) * (W / 2.0f)) c = Rgb(40, 40, 44);
      uint8_t *p = &rgb[(y * W + x) * 3];
      p[0] = c.r; p[1] = c.g; p[2] = c.b;
    }
  }
  std::string path = g_out + "/" + name;
  png::write_rgb(path.c_str(), rgb.data(), W, H);
  printf("wrote %s\n", path.c_str());
}

time_t parse_time(const char *s) {
  struct tm tmv = {};
  int y, mo, d, h = 0, mi = 0, se = 0;
  if (sscanf(s, "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &mi, &se) < 3) {
    fprintf(stderr, "bad --time, use 2026-12-20T22:00:00Z (UTC)\n");
    exit(1);
  }
  tmv.tm_year = y - 1900; tmv.tm_mon = mo - 1; tmv.tm_mday = d;
  tmv.tm_hour = h; tmv.tm_min = mi; tmv.tm_sec = se;
  return timegm(&tmv);
}

}  // namespace

int main(int argc, char **argv) {
  std::string root = ".";
  time_t t = time(nullptr);
  Settings s;
  s.lat = 40.7128; s.lon = -74.0060;
  snprintf(s.tz_name, sizeof s.tz_name, "America/New_York");
  for (int i = 1; i + 1 < argc; i += 2) {
    std::string k = argv[i];
    const char *v = argv[i + 1];
    if (k == "--time") t = parse_time(v);
    else if (k == "--lat") s.lat = atof(v);
    else if (k == "--lon") s.lon = atof(v);
    else if (k == "--tz") snprintf(s.tz_name, sizeof s.tz_name, "%s", v);
    else if (k == "--facing") s.facing_az = atoi(v);
    else if (k == "--out") g_out = v;
    else if (k == "--root") root = v;
    else if (k == "--clock24") s.clock24 = atoi(v) != 0;
    else if (k == "--names") s.const_names = atoi(v) != 0;
    else if (k == "--ring") s.moon_ring = atoi(v) != 0;
    else if (k == "--compass") s.sky_compass = atoi(v) != 0;
    else if (k == "--labels") s.sky_labels = atoi(v) != 0;
    else if (k == "--lines") s.const_lines = atoi(v) != 0;
    else if (k == "--margin") s.edge_margin = (uint8_t)atoi(v);
    else if (k == "--card-margin") s.card_margin = (uint8_t)atoi(v);
    else { fprintf(stderr, "unknown option %s\n", k.c_str()); return 1; }
  }
  if (!posix_tz_for(s.tz_name)) {
    fprintf(stderr, "unknown timezone %s\n", s.tz_name);
    return 1;
  }
  mkdir(g_out.c_str(), 0755);
  std::vector<uint8_t> albedo = load(root + "/assets/generated/moon_albedo.bin");
  std::vector<uint8_t> slope = load(root + "/assets/generated/moon_slope.bin");
  set_moon_maps(albedo.data(), (const int8_t *)slope.data());

  std::vector<uint16_t> a(W * H), b(W * H);
  Framebuffer fb{a.data(), W, H}, scratch{b.data(), W, H};
  App app;
  app.begin(fb, scratch);
  app.set_settings(s);
  Observer obs;
  obs.lat = s.lat; obs.lon = s.lon;

  // Moon face, as the app draws it.
  app.show_face(Face::Moon, t);
  app.update(t);
  save(fb, "moon.png");
  const MoonInfo &m = app.moon();
  printf("moon: %s %.1f%% age %.1f d, alt %.1f az %.1f, dist %.0f km\n", m.phase_name, m.illum * 100, m.age_days,
         m.alt, m.az, m.dist_km);
  char msgs[6][64];
  int n = moon_messages(m, s, msgs, 6);
  for (int i = 0; i < n; i++) printf("  ring: %s\n", msgs[i]);

  // A month of phases, north up, for checking the renderer.
  {
    Settings ns = s;
    ns.moon_north_up = true;
    for (int i = 0; i < 8; i++) {
      MoonInfo mi = moon_info(t + (time_t)(i * 29.53 / 8 * 86400), obs, false);
      draw_moon_base(fb, mi, ns);
      char name[32];
      snprintf(name, sizeof name, "phase_%d.png", i);
      save(fb, name);
    }
  }

  // Sky face.
  NightPlan plan = plan_night(t, obs);
  draw_sky_chart(fb, plan.view, obs, s, plan.preview);
  save(fb, "sky.png");
  PlanetCard cards[7];
  int nc = planets_tonight(plan, obs, cards, 7);
  for (int i = 0; i < nc; i++) {
    draw_planet_card(fb, cards[i], plan, obs, s);
    char name[32];
    snprintf(name, sizeof name, "card_%s.png", body_name(cards[i].body));
    save(fb, name);
  }
  Highlight hs[6];
  int nh = find_highlights(plan, obs, s, hs, 6);
  for (int i = 0; i < nh; i++) {
    draw_highlight(fb, hs[i], obs, s);
    char name[32];
    snprintf(name, sizeof name, "highlight_%d.png", i);
    save(fb, name);
    printf("  highlight: %s / %s / %s\n", hs[i].title, hs[i].line1, hs[i].line2);
  }

  // Setup screens.
  draw_setup_wifi(fb, "MoonDisplay-7F3A", "k4pr9xmt");
  save(fb, "setup_wifi.png");
  draw_setup_wifi(fb, "MoonDisplay-7F3A", "k4pr9xmt", "Wrong password");
  save(fb, "setup_wifi_error.png");
  draw_progress(fb, "Joining Wi-Fi", 0.4f, "Apollo Home 5G");
  save(fb, "joining_wifi.png");
  draw_setup_link(fb, "http://192.168.1.42/", "moon.local");
  save(fb, "setup_link.png");
  return 0;
}
