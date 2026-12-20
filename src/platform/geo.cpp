#include "platform/geo.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>

#include "astro/tz.h"

namespace geo {

bool locate_by_ip(sky::Settings &s) {
  // ip-api.com: free for non-commercial use, plain HTTP, no key.
  HTTPClient http;
  http.setTimeout(8000);
  if (!http.begin("http://ip-api.com/json/?fields=status,lat,lon,timezone,city,country")) return false;
  int code = http.GET();
  if (code != 200) {
    http.end();
    return false;
  }
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, http.getString());
  http.end();
  if (err || strcmp(doc["status"] | "", "success") != 0) return false;
  s.lat = doc["lat"] | s.lat;
  s.lon = doc["lon"] | s.lon;
  const char *city = doc["city"] | "";
  const char *country = doc["country"] | "";
  if (*city && *country) snprintf(s.city, sizeof s.city, "%s, %s", city, country);
  else snprintf(s.city, sizeof s.city, "%s", city);
  const char *tz = doc["timezone"] | "";
  if (sky::posix_tz_for(tz)) snprintf(s.tz_name, sizeof s.tz_name, "%s", tz);
  s.location_set = true;
  return true;
}

}  // namespace geo
