// Thin wrapper over Astronomy Engine: everything the two faces need to know about
// the Sun, Moon and planets, in plain structs. Times are Unix seconds (UTC).
#pragma once
#include <stdint.h>
#include <time.h>

#include "astronomy.h"
#include "core/vec.h"

namespace sky {

struct Observer {
  double lat = 0, lon = 0, height = 0;
  astro_observer_t ae() const { return Astronomy_MakeObserver(lat, lon, height); }
};

astro_time_t to_astro(time_t t);
time_t from_astro(astro_time_t t);

// The frame a body is drawn in. All vectors are unit vectors in J2000 equatorial
// coordinates (EQJ). The screen frame is right/up/toward-the-viewer.
struct SphereGeom {
  Vec3 right, up, toward;   // screen axes
  Vec3 bx, by, bz;          // body-fixed axes: prime meridian, 90 deg east, north pole
  Vec3 sun;                 // from the body's centre toward the Sun
};

struct MoonInfo {
  time_t t = 0;
  double illum = 0;        // illuminated fraction 0..1
  double phase_lon = 0;    // 0 new, 90 first quarter, 180 full, 270 last quarter
  double phase_angle = 0;  // Sun-Moon-observer angle in degrees
  double age_days = 0;     // days since the last new Moon
  double dist_km = 384400;
  double alt = 0, az = 0;  // topocentric, degrees
  const char *phase_name = "";
  // Filled when events are requested (0 when not found).
  time_t next_rise = 0, next_set = 0;
  time_t next_new = 0, next_first = 0, next_full = 0, next_last = 0;
  // Rendering geometry.
  Vec3 to_moon;            // observer -> Moon
  Vec3 sun_from_moon;      // Moon -> Sun
  Vec3 sun_geo;            // Earth -> Sun
  Vec3 moon_geo_km;        // Earth's centre -> Moon's centre, km
  Vec3 north;              // celestial pole of date
  Vec3 zenith;             // observer's zenith
  Vec3 bx, by, bz;         // lunar body axes
  double libration_lon = 0, libration_lat = 0;  // from Astronomy_Libration, for checks
};

MoonInfo moon_info(time_t t, const Observer &obs, bool with_events);
// Screen frame for the Moon, either as it stands in the observer's sky (zenith up) or north up.
SphereGeom moon_geom(const MoonInfo &m, bool north_up);

struct BodyPos {
  astro_body_t body = BODY_INVALID;
  double ra = 0, dec = 0;   // of date, hours and degrees
  double alt = 0, az = 0;   // degrees, no refraction
  double mag = 0;
  double dist_au = 0;
  double ring_tilt = 0;     // Saturn only
  double phase_angle = 0;
};
BodyPos body_pos(astro_body_t body, time_t t, const Observer &obs);
// Screen frame for a planet drawn with the observer's zenith up, or with its own north pole up.
SphereGeom planet_geom(astro_body_t body, time_t t, const Observer &obs, bool pole_up = false);
// Angular separation in degrees between two bodies as seen by the observer.
double separation_deg(const BodyPos &a, const BodyPos &b);

// Next rise or set within limit_days, or 0.
time_t next_rise(astro_body_t body, time_t t, const Observer &obs, double limit_days = 1.2);
time_t next_set(astro_body_t body, time_t t, const Observer &obs, double limit_days = 1.2);
// Next time after t the Sun's altitude crosses alt_deg going down (dusk) or up (dawn), or 0.
time_t sun_crossing(time_t t, const Observer &obs, double alt_deg, bool rising, double limit_days = 1.2);

// 3x3 rotation from EQJ to the observer's horizon frame (x north, y west, z zenith).
struct Mat3 { float m[3][3]; };
Mat3 eqj_to_hor(time_t t, const Observer &obs);

const char *body_name(astro_body_t body);
const char *constellation_of(astro_body_t body, time_t t, const Observer &obs);
const char *compass_name(double az_deg);        // "Southeast"
const char *compass_short(double az_deg);       // "SE"

// Local-time formatting (uses the process TZ, set with set_timezone()).
void set_timezone(const char *posix_tz);
void fmt_time(char *out, int n, time_t t, bool clock24);        // "9:05 PM" or "21:05"
void fmt_day(char *out, int n, time_t t, bool clock24);         // "Fri, Dec 26" or "Fri 26 Dec"
int local_hour(time_t t);
struct tm local_tm(time_t t);

}  // namespace sky
