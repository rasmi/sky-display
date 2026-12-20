#include "core/assets.h"

namespace sky {

static MoonMaps g_maps;

void set_moon_maps(const uint8_t *albedo, const int8_t *slope) {
  g_maps.albedo = albedo;
  g_maps.slope = slope;
}

const MoonMaps &moon_maps() { return g_maps; }

}  // namespace sky
