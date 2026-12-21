#include "platform/storage.h"

#include <Preferences.h>

namespace storage {

namespace {
Preferences g_prefs;
// Bump when Settings changes layout; stored settings then fall back to defaults.
const uint32_t kSettingsVersion = 6;
}  // namespace

void begin() { g_prefs.begin("sky", false); }

sky::Settings load_settings() {
  sky::Settings s;
  uint32_t ver = g_prefs.getUInt("ver", 0);
  // Versions 3 to 5 are the same layout without fields that now sit in what was padding:
  // sky_cards (added in 4), edge_margin (5) and card_margin (6).
  if (ver >= 3 && ver <= kSettingsVersion && g_prefs.getBytesLength("settings") == sizeof(s)) {
    g_prefs.getBytes("settings", &s, sizeof(s));
    if (ver < 4) s.sky_cards = sky::Settings().sky_cards;
    if (ver < 5) s.edge_margin = sky::Settings().edge_margin;
    if (ver < 6) s.card_margin = sky::Settings().card_margin;
  }
  return s;
}

void save_settings(const sky::Settings &s) {
  g_prefs.putBytes("settings", &s, sizeof(s));
  g_prefs.putUInt("ver", kSettingsVersion);
}

bool load_wifi(char *ssid, int ssid_len, char *pass, int pass_len) {
  if (!g_prefs.isKey("ssid")) return false;
  g_prefs.getString("ssid", ssid, ssid_len);
  g_prefs.getString("pass", pass, pass_len);
  return ssid[0] != 0;
}

void save_wifi(const char *ssid, const char *pass) {
  g_prefs.putString("ssid", ssid);
  g_prefs.putString("pass", pass);
  g_prefs.putBool("linkshown", false);
}

void forget_wifi() {
  g_prefs.remove("ssid");
  g_prefs.remove("pass");
  g_prefs.putBool("linkshown", false);
}

int quick_boots() { return g_prefs.getUChar("quickboots", 0); }
void set_quick_boots(int n) { g_prefs.putUChar("quickboots", (uint8_t)n); }

bool link_shown() { return g_prefs.getBool("linkshown", false); }
void set_link_shown(bool shown) { g_prefs.putBool("linkshown", shown); }

}  // namespace storage
