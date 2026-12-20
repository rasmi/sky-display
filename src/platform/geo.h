// Location and timezone from the public IP address (city level).
#pragma once
#include "app/settings.h"

namespace geo {

// Fills lat, lon, city and tz_name. Returns false if the lookup failed.
bool locate_by_ip(sky::Settings &s);

}  // namespace geo
