#include "faces/moon/moon_render.h"

#include <math.h>

#include "core/assets.h"

namespace sky {

namespace {

struct F3 {
  float x, y, z;
};
inline F3 f3(Vec3 v) { return {(float)v.x, (float)v.y, (float)v.z}; }
inline F3 in_body(Vec3 v, const SphereGeom &g) { return {(float)dot(v, g.bx), (float)dot(v, g.by), (float)dot(v, g.bz)}; }
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float smoothstep(float a, float b, float x) {
  float t = clampf((x - a) / (b - a), 0, 1);
  return t * t * (3 - 2 * t);
}

float g_srgb_lut[256];
bool g_lut_ready = false;
void init_lut() {
  if (g_lut_ready) return;
  for (int i = 0; i < 256; i++) {
    float c = i / 255.0f;
    g_srgb_lut[i] = c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
  }
  g_lut_ready = true;
}

// Write a display-encoded colour, blending with the existing pixel by coverage.
inline void put(Framebuffer &fb, int x, int y, float r, float g, float b, float cov) {
  if (cov < 1.0f) {
    if (!fb.inside(x, y)) return;
    Rgb d = unpack565(fb.px[y * fb.w + x]);
    r = r * cov + d.r / 255.0f * (1 - cov);
    g = g * cov + d.g / 255.0f * (1 - cov);
    b = b * cov + d.b / 255.0f * (1 - cov);
  }
  fb.put_dither(x, y, r, g, b);
}

// Hapke-style lunar-Lambert weighting (McEwen 1991): how much of the reflectance follows
// Lommel-Seeliger at a given phase angle.
float lunar_L(float alpha_deg) {
  float a = alpha_deg;
  return clampf(1.0f - 0.019f * a + 2.42e-4f * a * a - 1.46e-6f * a * a * a, 0.0f, 1.0f);
}

}  // namespace

void render_moon(Framebuffer &fb, float cx, float cy, float radius, const MoonInfo &m, const MoonStyle &s) {
  render_moon(fb, cx, cy, radius, m, moon_geom(m, s.north_up), s);
}

void render_moon(Framebuffer &fb, float cx, float cy, float radius, const MoonInfo &m, const SphereGeom &g,
                 const MoonStyle &s) {
  init_lut();
  const MoonMaps &maps = moon_maps();
  if (!maps.albedo) return;
  F3 R = in_body(g.right, g), U = in_body(g.up, g), T = in_body(g.toward, g), S = in_body(g.sun, g);
  const float L = lunar_L((float)m.phase_angle);
  const float earth_frac = (float)((1 - cos(m.phase_angle * kDeg)) / 2);
  const float es = 0.010f * s.earthshine * earth_frac;
  const float exposure = 1.15f * s.exposure;
  const float slope_k = s.relief / MOON_SLOPE_SCALE;

  // Earth's shadow, only worth testing near full Moon.
  const bool shadow = s.eclipse && m.phase_angle < 4.0;
  F3 a = f3(-m.sun_geo), c = f3(m.moon_geo_km);
  F3 wr = f3(g.right), wu = f3(g.up), wt = f3(g.toward);

  const int W = MOON_MAP_W, H = MOON_MAP_H;
  int y0 = (int)floorf(cy - radius - 1), y1 = (int)ceilf(cy + radius + 1);
  int x0 = (int)floorf(cx - radius - 1), x1 = (int)ceilf(cx + radius + 1);
  for (int y = y0; y <= y1; y++) {
    if (y < 0 || y >= fb.h) continue;
    for (int x = x0; x <= x1; x++) {
      if (x < 0 || x >= fb.w) continue;
      float dx = (x + 0.5f - cx) / radius, dy = -(y + 0.5f - cy) / radius;
      float d2 = dx * dx + dy * dy;
      float d = sqrtf(d2);
      float cov = clampf(radius + 0.5f - d * radius, 0, 1);
      if (cov <= 0) continue;
      if (d > 0.995f) {
        dx *= 0.995f / d;
        dy *= 0.995f / d;
        d2 = 0.995f * 0.995f;
      }
      float sz = sqrtf(1 - d2);
      float px = dx * R.x + dy * U.x + sz * T.x;
      float py = dx * R.y + dy * U.y + sz * T.y;
      float pz = dx * R.z + dy * U.z + sz * T.z;
      float lon = atan2f(py, px), lat = asinf(clampf(pz, -1, 1));
      float u = (lon * (float)(0.5 / M_PI) + 0.5f) * W - 0.5f;
      float v = (0.5f - lat * (float)(1.0 / M_PI)) * H - 0.5f;
      int iu = (int)floorf(u), iv = (int)floorf(v);
      float fu = u - iu, fv = v - iv;
      int iu0 = (iu % W + W) % W, iu1 = (iu0 + 1) % W;
      int iv0 = iv < 0 ? 0 : (iv >= H ? H - 1 : iv), iv1 = iv + 1 >= H ? H - 1 : (iv + 1 < 0 ? 0 : iv + 1);
      int i00 = iv0 * W + iu0, i10 = iv0 * W + iu1, i01 = iv1 * W + iu0, i11 = iv1 * W + iu1;
      float w00 = (1 - fu) * (1 - fv), w10 = fu * (1 - fv), w01 = (1 - fu) * fv, w11 = fu * fv;
      float A = g_srgb_lut[maps.albedo[i00]] * w00 + g_srgb_lut[maps.albedo[i10]] * w10 +
                g_srgb_lut[maps.albedo[i01]] * w01 + g_srgb_lut[maps.albedo[i11]] * w11;
      float gx = (maps.slope[i00 * 2] * w00 + maps.slope[i10 * 2] * w10 + maps.slope[i01 * 2] * w01 +
                  maps.slope[i11 * 2] * w11) * slope_k;
      float gy = (maps.slope[i00 * 2 + 1] * w00 + maps.slope[i10 * 2 + 1] * w10 + maps.slope[i01 * 2 + 1] * w01 +
                  maps.slope[i11 * 2 + 1] * w11) * slope_k;

      // Tilt the sphere normal by the terrain slope (east, north tangent vectors).
      // Fade relief out toward the limb, where foreshortened slopes only add noise.
      float fade = smoothstep(0.0f, 0.35f, sz);
      gx *= fade;
      gy *= fade;
      float rho = sqrtf(px * px + py * py);
      float nx = px, ny = py, nz = pz;
      if (rho > 1e-4f) {
        float ex = -py / rho, ey = px / rho;
        float qx = -pz * px / rho, qy = -pz * py / rho, qz = rho;
        nx -= gx * ex + gy * qx;
        ny -= gx * ey + gy * qy;
        nz -= gy * qz;
        float inv = 1.0f / sqrtf(nx * nx + ny * ny + nz * nz);
        nx *= inv; ny *= inv; nz *= inv;
      }
      float mu0 = nx * S.x + ny * S.y + nz * S.z;
      float mu = fmaxf(nx * T.x + ny * T.y + nz * T.z, 0.02f);
      float mu0s = px * S.x + py * S.y + pz * S.z;   // smooth-sphere incidence, for a soft terminator
      if (mu0s > 0) mu0 = fmaxf(mu0, 0.2f * mu0s);   // no black specks on the sunlit side
      float lit = 0;
      if (mu0 > 0) lit = A * (2 * L * mu0 / (mu0 + mu) + (1 - L) * mu0);
      lit *= smoothstep(-0.012f, 0.008f, mu0s);

      if (shadow) {
        float wx = c.x + 1737.4f * (dx * wr.x + dy * wu.x + sz * wt.x);
        float wy = c.y + 1737.4f * (dx * wr.y + dy * wu.y + sz * wt.y);
        float wz = c.z + 1737.4f * (dx * wr.z + dy * wu.z + sz * wt.z);
        float qa = wx * a.x + wy * a.y + wz * a.z;
        float ox = wx - qa * a.x, oy = wy - qa * a.y, oz = wz - qa * a.z;
        float perp = sqrtf(ox * ox + oy * oy + oz * oz);
        float ru = 1.02f * (6378.0f - qa * (696000.0f - 6378.0f) / 1.496e8f);
        float rp = 1.02f * (6378.0f + qa * (696000.0f + 6378.0f) / 1.496e8f);
        if (perp < rp) {
          float f = perp <= ru ? 0 : smoothstep(0, 1, (perp - ru) / (rp - ru));
          float glow = perp <= ru ? (0.35f + 0.65f * perp / ru) : 1.0f;  // umbra is lighter near its edge
          float red = (1 - f) * 0.08f * glow * A;
          float base = lit * f;
          float rr = base + red, gg = base + red * 0.42f, bb = base + red * 0.2f;
          float k = exposure;
          put(fb, x, y, sqrtf(clampf(rr * k, 0, 1)), sqrtf(clampf(gg * k, 0, 1)), sqrtf(clampf(bb * k, 0, 1)), cov);
          continue;
        }
      }

      float e = es * A * (0.55f + 0.45f * sz);
      float r = (lit * 1.00f + e * 0.86f) * exposure;
      float gg = (lit * 0.985f + e * 0.93f) * exposure;
      float b = (lit * 0.955f + e * 1.00f) * exposure;
      put(fb, x, y, sqrtf(clampf(r, 0, 1)), sqrtf(clampf(gg, 0, 1)), sqrtf(clampf(b, 0, 1)), cov);
    }
  }
}

SphereGeom rotate_screen(const SphereGeom &g, double angle_deg) {
  double b = angle_deg * kDeg;
  SphereGeom r = g;
  r.up = g.up * cos(b) - g.right * sin(b);
  r.right = g.right * cos(b) + g.up * sin(b);
  return r;
}

// ---------------------------------------------------------------------------
// Planets

namespace {

uint32_t hash3(int x, int y, int z) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 2147483647u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}

float value_noise(float x, float y, float z) {
  int ix = (int)floorf(x), iy = (int)floorf(y), iz = (int)floorf(z);
  float fx = x - ix, fy = y - iy, fz = z - iz;
  fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy); fz = fz * fz * (3 - 2 * fz);
  float v = 0;
  for (int k = 0; k < 8; k++) {
    int dx = k & 1, dy = (k >> 1) & 1, dz = (k >> 2) & 1;
    float w = (dx ? fx : 1 - fx) * (dy ? fy : 1 - fy) * (dz ? fz : 1 - fz);
    v += w * (hash3(ix + dx, iy + dy, iz + dz) & 0xFFFF) / 65535.0f;
  }
  return v;
}

float fbm(float x, float y, float z) {
  return 0.5f * value_noise(x, y, z) + 0.3f * value_noise(x * 2.1f, y * 2.1f, z * 2.1f) +
         0.2f * value_noise(x * 4.3f, y * 4.3f, z * 4.3f);
}

struct Band {
  float lat;  // upper edge, degrees, from north to south
  float r, g, b;
};

void band_colour(const Band *bands, int n, float lat_deg, float *rgb) {
  for (int i = 0; i < n; i++) {
    if (lat_deg >= bands[i].lat || i == n - 1) {
      rgb[0] = bands[i].r; rgb[1] = bands[i].g; rgb[2] = bands[i].b;
      return;
    }
  }
}

// Linear-light surface colour of a planet at body-fixed unit vector p.
void surface(astro_body_t body, float px, float py, float pz, float *rgb) {
  float lat = asinf(clampf(pz, -1, 1)) * (float)(180.0 / M_PI);
  switch (body) {
    case BODY_JUPITER: {
      static const Band bands[] = {
          {60, .42f, .40f, .37f}, {40, .58f, .52f, .45f}, {29, .66f, .60f, .50f}, {22, .50f, .38f, .28f},
          {17, .78f, .72f, .60f}, {8, .45f, .33f, .24f},  {-8, .82f, .76f, .62f}, {-18, .43f, .31f, .22f},
          {-27, .80f, .73f, .60f}, {-37, .56f, .47f, .38f}, {-60, .62f, .57f, .50f}, {-90, .42f, .40f, .37f}};
      band_colour(bands, sizeof(bands) / sizeof(bands[0]), lat, rgb);
      float n = fbm(px * 6 + lat * 0.08f, py * 6, pz * 30);
      for (int i = 0; i < 3; i++) rgb[i] *= 0.88f + 0.24f * n;
      break;
    }
    case BODY_SATURN: {
      static const Band bands[] = {{70, .55f, .52f, .42f}, {45, .66f, .60f, .45f}, {25, .74f, .66f, .48f},
                                   {8, .80f, .72f, .52f},  {-8, .85f, .77f, .56f}, {-25, .78f, .70f, .51f},
                                   {-45, .70f, .63f, .46f}, {-90, .58f, .54f, .43f}};
      band_colour(bands, sizeof(bands) / sizeof(bands[0]), lat, rgb);
      break;
    }
    case BODY_MARS: {
      float n = fbm(px * 3 + 7, py * 3, pz * 3);
      float dark = smoothstep(0.45f, 0.62f, n);
      rgb[0] = 0.72f - 0.30f * dark; rgb[1] = 0.36f - 0.14f * dark; rgb[2] = 0.20f - 0.08f * dark;
      if (fabsf(lat) > 72) {
        float k = smoothstep(72, 80, fabsf(lat));
        for (int i = 0; i < 3; i++) rgb[i] = rgb[i] * (1 - k) + 0.92f * k;
      }
      break;
    }
    case BODY_VENUS: {
      float n = fbm(px * 2, py * 2, pz * 2);
      rgb[0] = 0.92f; rgb[1] = 0.86f - 0.05f * n; rgb[2] = 0.70f - 0.08f * n;
      break;
    }
    case BODY_MERCURY: {
      float n = fbm(px * 5, py * 5, pz * 5);
      float k = 0.45f + 0.3f * n;
      rgb[0] = k; rgb[1] = k * 0.96f; rgb[2] = k * 0.92f;
      break;
    }
    case BODY_URANUS:
      rgb[0] = 0.55f; rgb[1] = 0.80f; rgb[2] = 0.84f;
      break;
    case BODY_NEPTUNE:
      rgb[0] = 0.30f; rgb[1] = 0.45f; rgb[2] = 0.85f;
      break;
    default:
      rgb[0] = rgb[1] = rgb[2] = 0.6f;
  }
}

float flattening(astro_body_t body) {
  switch (body) {
    case BODY_JUPITER: return 0.0649f;
    case BODY_SATURN: return 0.0980f;
    case BODY_URANUS: return 0.0229f;
    case BODY_NEPTUNE: return 0.0171f;
    default: return 0;
  }
}

// Saturn's main rings: radius in equatorial radii -> opacity, brightness.
void ring_at(float r, float *opacity, float *bright) {
  *opacity = 0; *bright = 0;
  if (r < 1.239f || r > 2.269f) return;
  if (r < 1.527f) { *opacity = 0.12f; *bright = 0.35f; return; }           // C ring
  if (r < 1.951f) {                                                        // B ring
    float t = (r - 1.527f) / (1.951f - 1.527f);
    *opacity = 0.85f; *bright = 0.80f + 0.15f * sinf(t * 3.1f); return;
  }
  if (r < 2.027f) { *opacity = 0.08f; *bright = 0.30f; return; }           // Cassini division
  if (r > 2.209f && r < 2.219f) { *opacity = 0.1f; *bright = 0.3f; return; }  // Encke gap
  *opacity = 0.60f; *bright = 0.70f;                                       // A ring
}

}  // namespace

void render_planet(Framebuffer &fb, float cx, float cy, float radius, astro_body_t body, const SphereGeom &g,
                   float exposure) {
  F3 R = in_body(g.right, g), U = in_body(g.up, g), T = in_body(g.toward, g), S = in_body(g.sun, g);
  const float f = flattening(body);
  const float k = 1.0f / ((1 - f) * (1 - f));   // metric for the oblate spheroid
  const bool rings = body == BODY_SATURN;
  const float extent = rings ? 2.3f : 1.02f;
  const float minnaert = (body == BODY_JUPITER || body == BODY_SATURN || body == BODY_URANUS || body == BODY_NEPTUNE)
                             ? 0.85f : (body == BODY_VENUS ? 0.6f : 0.8f);
  const int ss = radius < 30 ? 3 : 2;   // supersampling per axis
  float ring_rgb[3] = {0.86f, 0.78f, 0.62f};
  int y0 = (int)floorf(cy - radius * extent), y1 = (int)ceilf(cy + radius * extent);
  int x0 = (int)floorf(cx - radius * extent), x1 = (int)ceilf(cx + radius * extent);
  for (int y = y0; y <= y1; y++) {
    if (y < 0 || y >= fb.h) continue;
    for (int x = x0; x <= x1; x++) {
      if (x < 0 || x >= fb.w) continue;
      float acc[3] = {0, 0, 0}, cover = 0;
      for (int sy = 0; sy < ss; sy++) {
        for (int sx = 0; sx < ss; sx++) {
          float dx = (x + (sx + 0.5f) / ss - cx) / radius, dy = -(y + (sy + 0.5f) / ss - cy) / radius;
          float p0x = dx * R.x + dy * U.x, p0y = dx * R.y + dy * U.y, p0z = dx * R.z + dy * U.z;
          // Ray p0 + t*T against x^2 + y^2 + k z^2 = 1.
          float qa = T.x * T.x + T.y * T.y + k * T.z * T.z;
          float qb = 2 * (p0x * T.x + p0y * T.y + k * p0z * T.z);
          float qc = p0x * p0x + p0y * p0y + k * p0z * p0z - 1;
          float disc = qb * qb - 4 * qa * qc;
          bool hit = disc >= 0;
          float tp = hit ? (-qb + sqrtf(disc)) / (2 * qa) : -1e9f;
          float col[3] = {0, 0, 0};
          float a = 0;
          if (hit) {
            float hx = p0x + tp * T.x, hy = p0y + tp * T.y, hz = p0z + tp * T.z;
            float nx = hx, ny = hy, nz = hz * k;
            float inv = 1.0f / sqrtf(nx * nx + ny * ny + nz * nz);
            nx *= inv; ny *= inv; nz *= inv;
            float mu0 = nx * S.x + ny * S.y + nz * S.z, mu = fmaxf(nx * T.x + ny * T.y + nz * T.z, 0.05f);
            float lit = mu0 > 0 ? powf(mu0, minnaert) * powf(mu, minnaert - 1) : 0;
            if (rings && mu0 > 0 && fabsf(S.z) > 1e-4f) {
              float ts = -hz / S.z;   // ring shadow on the globe
              if (ts > 0) {
                float rx = hx + ts * S.x, ry = hy + ts * S.y;
                float op, br;
                ring_at(sqrtf(rx * rx + ry * ry), &op, &br);
                lit *= 1 - op * 0.9f;
              }
            }
            float rgb[3];
            surface(body, hx, hy, hz, rgb);
            for (int i = 0; i < 3; i++) col[i] = rgb[i] * lit;
            a = 1;
          }
          if (rings && fabsf(T.z) > 1e-4f) {
            float tr = -p0z / T.z;
            float rx = p0x + tr * T.x, ry = p0y + tr * T.y;
            float rr = sqrtf(rx * rx + ry * ry);
            float op, br;
            ring_at(rr, &op, &br);
            if (op > 0 && (!hit || tr > tp)) {
              bool lit_side = (S.z > 0) == (T.z > 0);
              float light = lit_side ? br * fminf(1.0f, fabsf(S.z) * 8 + 0.35f) : br * 0.12f;
              // Globe's shadow on the rings.
              float along = rx * S.x + ry * S.y;
              if (along < 0) {
                float ox = rx - along * S.x, oy = ry - along * S.y, oz = -along * S.z;
                if (ox * ox + oy * oy + oz * oz < 1.0f) light *= 0.05f;
              }
              for (int i = 0; i < 3; i++) col[i] = col[i] * (1 - op) + ring_rgb[i] * light * op;
              a = a + (1 - a) * op;
            }
          }
          for (int i = 0; i < 3; i++) acc[i] += col[i];
          cover += a;
        }
      }
      float n = (float)(ss * ss);
      cover /= n;
      if (cover <= 0.001f) continue;
      // acc holds premultiplied linear colour; unpremultiply to blend over the background.
      float r = sqrtf(clampf(acc[0] / n / cover * exposure, 0, 1));
      float gg = sqrtf(clampf(acc[1] / n / cover * exposure, 0, 1));
      float b = sqrtf(clampf(acc[2] / n / cover * exposure, 0, 1));
      put(fb, x, y, r, gg, b, cover);
    }
  }
}

}  // namespace sky
