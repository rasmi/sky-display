// IANA timezone names to POSIX TZ strings, so daylight saving works offline.
#pragma once

namespace sky {

// Returns the POSIX TZ string for an IANA name such as "Europe/London", or nullptr.
const char *posix_tz_for(const char *iana);
int tz_count();
const char *tz_name(int i);

}  // namespace sky
