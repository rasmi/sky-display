#include "astro/tz.h"

#include <string.h>

#include "tz_table.h"

namespace sky {

const char *posix_tz_for(const char *iana) {
  if (!iana) return nullptr;
  int lo = 0, hi = TZ_COUNT - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    int c = strcmp(TZ_TABLE[mid].name, iana);
    if (c == 0) return TZ_TABLE[mid].posix;
    if (c < 0) lo = mid + 1; else hi = mid - 1;
  }
  return nullptr;
}

int tz_count() { return TZ_COUNT; }
const char *tz_name(int i) { return (i >= 0 && i < TZ_COUNT) ? TZ_TABLE[i].name : nullptr; }

}  // namespace sky
