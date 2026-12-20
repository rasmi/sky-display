#include "astro/astro.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace sky {

namespace {
const double kJ2000Unix = 946728000.0;  // 2000-01-01T12:00:00Z
const double kKmPerAu = 149597870.7;

Vec3 v3(astro_vector_t v) { return {v.x, v.y, v.z}; }
astro_vector_t av(Vec3 v, astro_time_t t) {
  astro_vector_t r;
  r.status = ASTRO_SUCCESS;
  r.x = v.x; r.y = v.y; r.z = v.z; r.t = t;
  return r;
}
Vec3 rotate(astro_rotation_t r, Vec3 v, astro_time_t t) { return v3(Astronomy_RotateVector(r, av(v, t))); }

void body_axes(astro_body_t body, astro_time_t t, Vec3 &bx, Vec3 &by, Vec3 &bz) {
  astro_axis_t ax = Astronomy_RotationAxis(body, &t);
  double a0 = ax.ra * 15.0 * kDeg, w = ax.spin * kDeg;
  bz = v3(ax.north);
  Vec3 node(-sin(a0), cos(a0), 0);         // ascending node of the body's equator on the J2000 equator
  Vec3 q = cross(bz, node);
  bx = normalize(node * cos(w) + q * sin(w));
  by = cross(bz, bx);
}

// Build the screen frame for something seen along `to_body` with `up_hint` up.
void screen_axes(Vec3 to_body, Vec3 up_hint, Vec3 fallback, SphereGeom &g) {
  g.toward = -to_body;
  Vec3 up = up_hint - to_body * dot(up_hint, to_body);
  if (length(up) < 1e-6) up = fallback - to_body * dot(fallback, to_body);
  g.up = normalize(up);
  g.right = cross(g.up, g.toward);
}

const char *phase_name_for(double lon) {
  if (lon < 6 || lon >= 354) return "New Moon";
  if (lon < 84) return "Waxing crescent";
  if (lon < 96) return "First quarter";
  if (lon < 174) return "Waxing gibbous";
  if (lon < 186) return "Full Moon";
  if (lon < 264) return "Waning gibbous";
  if (lon < 276) return "Last quarter";
  return "Waning crescent";
}
}  // namespace

astro_time_t to_astro(time_t t) { return Astronomy_TimeFromDays(((double)t - kJ2000Unix) / 86400.0); }
time_t from_astro(astro_time_t t) { return (time_t)llround(t.ut * 86400.0 + kJ2000Unix); }

MoonInfo moon_info(time_t t, const Observer &obs, bool with_events) {
  MoonInfo m;
  m.t = t;
  astro_time_t at = to_astro(t);
  astro_observer_t o = obs.ae();

  Vec3 moon_geo = v3(Astronomy_GeoVector(BODY_MOON, at, ABERRATION));
  Vec3 sun_geo = v3(Astronomy_GeoVector(BODY_SUN, at, ABERRATION));
  Vec3 obs_geo = v3(Astronomy_ObserverVector(&at, o, EQUATOR_J2000));
  Vec3 topo = moon_geo - obs_geo;
  m.to_moon = normalize(topo);
  m.sun_from_moon = normalize(sun_geo - moon_geo);
  m.sun_geo = normalize(sun_geo);
  m.moon_geo_km = moon_geo * kKmPerAu;
  m.dist_km = length(topo) * kKmPerAu;
  m.phase_angle = acos(fmax(-1.0, fmin(1.0, dot(m.sun_from_moon, -m.to_moon)))) / kDeg;
  m.illum = (1 + cos(m.phase_angle * kDeg)) / 2;
  astro_angle_result_t ph = Astronomy_MoonPhase(at);
  m.phase_lon = ph.angle;
  m.phase_name = phase_name_for(ph.angle);

  m.north = rotate(Astronomy_Rotation_EQD_EQJ(&at), Vec3(0, 0, 1), at);
  m.zenith = rotate(Astronomy_Rotation_HOR_EQJ(&at, o), Vec3(0, 0, 1), at);
  body_axes(BODY_MOON, at, m.bx, m.by, m.bz);
  astro_libration_t lib = Astronomy_Libration(at);
  m.libration_lon = lib.elon;
  m.libration_lat = lib.elat;

  astro_equatorial_t eq = Astronomy_Equator(BODY_MOON, &at, o, EQUATOR_OF_DATE, ABERRATION);
  astro_horizon_t hor = Astronomy_Horizon(&at, o, eq.ra, eq.dec, REFRACTION_NONE);
  m.alt = hor.altitude;
  m.az = hor.azimuth;

  astro_search_result_t prev_new = Astronomy_SearchMoonPhase(0, Astronomy_AddDays(at, -31), 31);
  if (prev_new.status == ASTRO_SUCCESS) m.age_days = at.ut - prev_new.time.ut;
  if (with_events) {
    m.next_rise = next_rise(BODY_MOON, t, obs, 1.5);
    m.next_set = next_set(BODY_MOON, t, obs, 1.5);
    const double lons[4] = {0, 90, 180, 270};
    time_t *outs[4] = {&m.next_new, &m.next_first, &m.next_full, &m.next_last};
    for (int i = 0; i < 4; i++) {
      astro_search_result_t r = Astronomy_SearchMoonPhase(lons[i], at, 32);
      if (r.status == ASTRO_SUCCESS) *outs[i] = from_astro(r.time);
    }
  }
  return m;
}

SphereGeom moon_geom(const MoonInfo &m, bool north_up) {
  SphereGeom g;
  screen_axes(m.to_moon, north_up ? m.north : m.zenith, m.north, g);
  g.bx = m.bx; g.by = m.by; g.bz = m.bz;
  g.sun = m.sun_from_moon;
  return g;
}

BodyPos body_pos(astro_body_t body, time_t t, const Observer &obs) {
  BodyPos p;
  p.body = body;
  astro_time_t at = to_astro(t);
  astro_observer_t o = obs.ae();
  astro_equatorial_t eq = Astronomy_Equator(body, &at, o, EQUATOR_OF_DATE, ABERRATION);
  astro_horizon_t hor = Astronomy_Horizon(&at, o, eq.ra, eq.dec, REFRACTION_NONE);
  p.ra = eq.ra; p.dec = eq.dec; p.dist_au = eq.dist;
  p.alt = hor.altitude; p.az = hor.azimuth;
  if (body != BODY_SUN && body != BODY_MOON) {
    astro_illum_t il = Astronomy_Illumination(body, at);
    if (il.status == ASTRO_SUCCESS) {
      p.mag = il.mag;
      p.ring_tilt = il.ring_tilt;
      p.phase_angle = il.phase_angle;
    }
  } else {
    p.mag = body == BODY_SUN ? -26.7 : -12.0;
  }
  return p;
}

SphereGeom planet_geom(astro_body_t body, time_t t, const Observer &obs, bool pole_up) {
  SphereGeom g;
  astro_time_t at = to_astro(t);
  Vec3 geo = v3(Astronomy_GeoVector(body, at, ABERRATION));
  Vec3 helio = v3(Astronomy_HelioVector(body, at));
  Vec3 zen = rotate(Astronomy_Rotation_HOR_EQJ(&at, obs.ae()), Vec3(0, 0, 1), at);
  Vec3 north = rotate(Astronomy_Rotation_EQD_EQJ(&at), Vec3(0, 0, 1), at);
  body_axes(body, at, g.bx, g.by, g.bz);
  screen_axes(normalize(geo), pole_up ? g.bz : zen, north, g);
  g.sun = normalize(-helio);
  return g;
}

double separation_deg(const BodyPos &a, const BodyPos &b) {
  double ra1 = a.ra * 15 * kDeg, ra2 = b.ra * 15 * kDeg, d1 = a.dec * kDeg, d2 = b.dec * kDeg;
  double c = sin(d1) * sin(d2) + cos(d1) * cos(d2) * cos(ra1 - ra2);
  return acos(fmax(-1.0, fmin(1.0, c))) / kDeg;
}

time_t next_rise(astro_body_t body, time_t t, const Observer &obs, double limit_days) {
  astro_search_result_t r = Astronomy_SearchRiseSet(body, obs.ae(), DIRECTION_RISE, to_astro(t), limit_days);
  return r.status == ASTRO_SUCCESS ? from_astro(r.time) : 0;
}

time_t next_set(astro_body_t body, time_t t, const Observer &obs, double limit_days) {
  astro_search_result_t r = Astronomy_SearchRiseSet(body, obs.ae(), DIRECTION_SET, to_astro(t), limit_days);
  return r.status == ASTRO_SUCCESS ? from_astro(r.time) : 0;
}

time_t sun_crossing(time_t t, const Observer &obs, double alt_deg, bool rising, double limit_days) {
  astro_search_result_t r = Astronomy_SearchAltitude(BODY_SUN, obs.ae(), rising ? DIRECTION_RISE : DIRECTION_SET,
                                                     to_astro(t), limit_days, alt_deg);
  return r.status == ASTRO_SUCCESS ? from_astro(r.time) : 0;
}

Mat3 eqj_to_hor(time_t t, const Observer &obs) {
  astro_time_t at = to_astro(t);
  astro_rotation_t r = Astronomy_Rotation_EQJ_HOR(&at, obs.ae());
  Mat3 m;
  // Column j is the image of basis vector j.
  for (int j = 0; j < 3; j++) {
    Vec3 e(j == 0, j == 1, j == 2);
    Vec3 c = rotate(r, e, at);
    m.m[0][j] = (float)c.x; m.m[1][j] = (float)c.y; m.m[2][j] = (float)c.z;
  }
  return m;
}

const char *body_name(astro_body_t body) {
  switch (body) {
    case BODY_SUN: return "Sun";
    case BODY_MOON: return "Moon";
    case BODY_MERCURY: return "Mercury";
    case BODY_VENUS: return "Venus";
    case BODY_MARS: return "Mars";
    case BODY_JUPITER: return "Jupiter";
    case BODY_SATURN: return "Saturn";
    case BODY_URANUS: return "Uranus";
    case BODY_NEPTUNE: return "Neptune";
    default: return "?";
  }
}

const char *constellation_of(astro_body_t body, time_t t, const Observer &obs) {
  astro_time_t at = to_astro(t);
  astro_equatorial_t eq = Astronomy_Equator(body, &at, obs.ae(), EQUATOR_J2000, ABERRATION);
  astro_constellation_t c = Astronomy_Constellation(eq.ra, eq.dec);
  return c.status == ASTRO_SUCCESS ? c.name : "";
}

const char *compass_name(double az) {
  static const char *names[8] = {"North", "Northeast", "East", "Southeast", "South", "Southwest", "West", "Northwest"};
  int i = (int)floor(fmod(az + 22.5 + 360.0, 360.0) / 45.0) % 8;
  return names[i];
}

const char *compass_short(double az) {
  static const char *names[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
  int i = (int)floor(fmod(az + 22.5 + 360.0, 360.0) / 45.0) % 8;
  return names[i];
}

void set_timezone(const char *posix_tz) {
  setenv("TZ", posix_tz && *posix_tz ? posix_tz : "UTC0", 1);
  tzset();
}

struct tm local_tm(time_t t) {
  struct tm tmv;
  localtime_r(&t, &tmv);
  return tmv;
}

int local_hour(time_t t) { return local_tm(t).tm_hour; }

void fmt_time(char *out, int n, time_t t, bool clock24) {
  struct tm tmv = local_tm(t);
  if (clock24) {
    snprintf(out, n, "%02d:%02d", tmv.tm_hour, tmv.tm_min);
  } else {
    int h = tmv.tm_hour % 12;
    snprintf(out, n, "%d:%02d %s", h == 0 ? 12 : h, tmv.tm_min, tmv.tm_hour < 12 ? "AM" : "PM");
  }
}

void fmt_day(char *out, int n, time_t t, bool clock24) {
  static const char *wd[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  static const char *mo[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  struct tm tmv = local_tm(t);
  if (clock24)
    snprintf(out, n, "%s %d %s", wd[tmv.tm_wday], tmv.tm_mday, mo[tmv.tm_mon]);
  else
    snprintf(out, n, "%s, %s %d", wd[tmv.tm_wday], mo[tmv.tm_mon], tmv.tm_mday);
}

}  // namespace sky
