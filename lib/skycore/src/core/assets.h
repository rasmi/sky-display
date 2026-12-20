// Large binary assets. On the device they are embedded in flash by PlatformIO
// (board_build.embed_files); on a desktop the preview tool loads them from disk.
#pragma once
#include <stdint.h>

#include "moon_maps.h"

namespace sky {

struct MoonMaps {
  const uint8_t *albedo = nullptr;  // MOON_MAP_W * MOON_MAP_H, sRGB-encoded
  const int8_t *slope = nullptr;    // MOON_MAP_W * MOON_MAP_H * 2, (east, north)
};

void set_moon_maps(const uint8_t *albedo, const int8_t *slope);
const MoonMaps &moon_maps();

}  // namespace sky
