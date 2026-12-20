// The device's web server: the Wi-Fi setup page while in hotspot mode, then the
// settings page at http://moon.local, a small JSON API, and firmware updates.
#pragma once
#include <ArduinoJson.h>

#include <functional>

#include "app/settings.h"

namespace web {

struct Hooks {
  std::function<sky::Settings()> get_settings;
  std::function<void(const sky::Settings &)> apply_settings;
  std::function<void(JsonObject)> fill_status;
  std::function<bool()> locate;                         // IP lookup now
  std::function<void(const String &)> action;           // "next", "moon", "sky", "auto", "link"
  std::function<void(const String &, const String &)> join_wifi;   // try a network, save it if it works
  std::function<void(JsonObject)> wifi_status;          // how that attempt is going
  std::function<void()> forget_wifi;
  std::function<void(int percent)> ota_progress;        // -1 on failure
};

void begin(const Hooks &hooks);
void set_setup_mode(bool setup);   // hotspot captive portal on or off
void loop();

void settings_to_json(const sky::Settings &s, JsonObject o);
// Applies only the keys present in o.
void settings_from_json(JsonObjectConst o, sky::Settings &s);

}  // namespace web
