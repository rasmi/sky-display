// User settings, shared by the device (stored in NVS, edited from the web page)
// and the desktop preview tool.
#pragma once
#include <stdint.h>

namespace sky {

enum FaceMode : uint8_t { FACE_AUTO = 0, FACE_MOON = 1, FACE_SKY = 2, FACE_ROTATE = 3 };
enum RedMode : uint8_t { RED_OFF = 0, RED_ALWAYS = 1, RED_AT_NIGHT = 2 };

struct Settings {
  // Location. tz_name is an IANA name; the POSIX rule comes from the built-in table.
  double lat = 51.4779, lon = 0.0;  // Greenwich until the IP lookup or the user sets it
  char city[48] = "";
  char tz_name[48] = "Etc/UTC";
  bool location_set = false;     // true once located (IP lookup or user)
  bool location_manual = false;  // true when the user typed it; IP lookups then leave it alone

  // Which face, and how views cycle.
  uint8_t face_mode = FACE_AUTO;
  uint16_t rotate_min = 10;      // FACE_ROTATE period
  uint16_t view_secs = 25;       // sky views and moon info ring messages

  // Display care.
  uint8_t bright_day = 80;       // percent
  uint8_t bright_night = 20;     // percent, when the Sun is 6 deg below the horizon
  int8_t off_start = -1;         // local hour the screen turns off, -1 = never
  int8_t off_end = -1;           // local hour it turns back on
  uint8_t red_mode = RED_OFF;
  bool clock24 = false;

  // Moon face.
  bool moon_north_up = false;    // false: tilted as in your sky
  bool moon_ring = false;        // text ring near the rim; off lets the Moon fill the screen
  uint8_t earthshine = 60;       // 0..100

  // Sky face.
  uint16_t facing_az = 180;      // the compass direction the screen faces
  float mag_limit = 5.0f;
  bool const_lines = true;
  bool const_names = false;
  bool star_names = true;
  bool sky_labels = false;       // names of planets, bright stars and constellations
  bool sky_compass = false;      // N/E/S/W letters around the rim; off lets the chart fill the screen
  bool sky_cards = true;         // between charts, show cards for tonight's planets and events

  // Screen edge. Pixels the Moon, its text ring and the compass ring move in from the edge.
  // For the Moon alone it is the black gap left at the farthest point of the pixel shift.
  // The sky chart without the compass ignores it and fills the screen.
  uint8_t edge_margin = 4;
};

inline int edge_margin_px(const Settings &s) { return s.edge_margin > 40 ? 40 : s.edge_margin; }
// Radius of a Moon that fills the screen but for the edge margin. The 4 px taken off the 233 px
// half-width keep the edge on screen when the pixel shift moves the image 4 px.
inline float full_disc_radius(const Settings &s) { return (float)(233 - 4 - edge_margin_px(s)); }

}  // namespace sky
