#include "platform/web.h"

#include <DNSServer.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>

#include "astro/tz.h"
#include "platform/web_index_gz.h"

namespace web {

namespace {
WebServer g_server(80);
DNSServer g_dns;
Hooks g_hooks;
bool g_setup = false;
bool g_ota_ok = false;

void send_json(JsonDocument &doc, int code = 200) {
  String out;
  serializeJson(doc, out);
  g_server.sendHeader("Cache-Control", "no-store");
  g_server.send(code, "application/json", out);
}

void send_gz(const uint8_t *data, size_t len) {
  g_server.sendHeader("Content-Encoding", "gzip");
  g_server.sendHeader("Cache-Control", "no-cache");
  g_server.send_P(200, "text/html", (const char *)data, len);
}

bool read_body(JsonDocument &doc) {
  if (!g_server.hasArg("plain")) return false;
  return !deserializeJson(doc, g_server.arg("plain"));
}

void handle_root() {
  if (g_setup) send_gz(WEB_SETUP_GZ, WEB_SETUP_GZ_LEN);
  else send_gz(WEB_INDEX_GZ, WEB_INDEX_GZ_LEN);
}

void handle_not_found() {
  if (g_setup) {
    // Captive portal: send every unknown request (phone connectivity checks) to the setup page.
    g_server.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/", true);
    g_server.send(302, "text/plain", "");
    return;
  }
  g_server.send(404, "text/plain", "Not found");
}

void handle_scan() {
  int n = WiFi.scanNetworks(false, false);
  JsonDocument doc;
  JsonArray arr = doc["networks"].to<JsonArray>();
  for (int i = 0; i < n && i < 30; i++) {
    String ssid = WiFi.SSID(i);
    if (ssid.isEmpty()) continue;
    bool dup = false;
    for (JsonObject o : arr) dup |= ssid == (const char *)o["ssid"];
    if (dup) continue;
    JsonObject o = arr.add<JsonObject>();
    o["ssid"] = ssid;
    o["rssi"] = WiFi.RSSI(i);
    o["open"] = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
  }
  WiFi.scanDelete();
  send_json(doc);
}

void handle_wifi() {
  JsonDocument in;
  if (!read_body(in) || !in["ssid"].is<const char *>()) {
    g_server.send(400, "text/plain", "ssid required");
    return;
  }
  String ssid = in["ssid"].as<const char *>(), pass = in["pass"] | "";
  JsonDocument out;
  out["ok"] = true;
  send_json(out);
  g_hooks.join_wifi(ssid, pass);
}

void handle_wifi_status() {
  JsonDocument doc;
  g_hooks.wifi_status(doc.to<JsonObject>());
  send_json(doc);
}

void handle_get_settings() {
  JsonDocument doc;
  settings_to_json(g_hooks.get_settings(), doc.to<JsonObject>());
  send_json(doc);
}

void handle_post_settings() {
  JsonDocument in;
  if (!read_body(in)) {
    g_server.send(400, "text/plain", "bad JSON");
    return;
  }
  sky::Settings s = g_hooks.get_settings();
  settings_from_json(in.as<JsonObjectConst>(), s);
  g_hooks.apply_settings(s);
  handle_get_settings();
}

void handle_status() {
  JsonDocument doc;
  g_hooks.fill_status(doc.to<JsonObject>());
  send_json(doc);
}

void handle_timezones() {
  g_server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  g_server.send(200, "application/json", "[");
  String chunk;
  for (int i = 0; i < sky::tz_count(); i++) {
    chunk += i ? ",\"" : "\"";
    chunk += sky::tz_name(i);
    chunk += "\"";
    if (chunk.length() > 1000) {
      g_server.sendContent(chunk);
      chunk = "";
    }
  }
  chunk += "]";
  g_server.sendContent(chunk);
  g_server.sendContent("");
}

void handle_locate() {
  bool ok = g_hooks.locate();
  JsonDocument doc;
  doc["ok"] = ok;
  settings_to_json(g_hooks.get_settings(), doc["settings"].to<JsonObject>());
  send_json(doc, ok ? 200 : 502);
}

void handle_action() {
  g_hooks.action(g_server.arg("do"));
  JsonDocument doc;
  doc["ok"] = true;
  send_json(doc);
}

void handle_forget() {
  JsonDocument doc;
  doc["ok"] = true;
  send_json(doc);
  g_hooks.forget_wifi();
}

void handle_update_done() {
  g_server.sendHeader("Connection", "close");
  g_server.send(g_ota_ok ? 200 : 500, "text/plain", g_ota_ok ? "OK, restarting" : Update.errorString());
  if (g_ota_ok) {
    delay(500);
    ESP.restart();
  }
}

void handle_update_upload() {
  HTTPUpload &up = g_server.upload();
  static size_t total = 0;
  static int last_pct = -1;
  if (up.status == UPLOAD_FILE_START) {
    g_ota_ok = false;
    total = 0;
    last_pct = -1;
    size_t expected = g_server.hasHeader("X-Firmware-Size") ? g_server.header("X-Firmware-Size").toInt() : 0;
    if (!Update.begin(expected ? expected : UPDATE_SIZE_UNKNOWN)) g_hooks.ota_progress(-1);
    g_hooks.ota_progress(0);
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (Update.write(up.buf, up.currentSize) != up.currentSize) g_hooks.ota_progress(-1);
    total += up.currentSize;
    size_t expected = g_server.hasHeader("X-Firmware-Size") ? g_server.header("X-Firmware-Size").toInt() : 0;
    int pct = expected ? (int)(total * 100 / expected) : 50;
    if (pct / 5 != last_pct / 5) {
      last_pct = pct;
      g_hooks.ota_progress(pct);
    }
  } else if (up.status == UPLOAD_FILE_END) {
    g_ota_ok = Update.end(true);
    g_hooks.ota_progress(g_ota_ok ? 100 : -1);
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    g_hooks.ota_progress(-1);
  }
}

}  // namespace

void settings_to_json(const sky::Settings &s, JsonObject o) {
  o["lat"] = s.lat;
  o["lon"] = s.lon;
  o["city"] = s.city;
  o["tz_name"] = s.tz_name;
  o["location_set"] = s.location_set;
  o["location_manual"] = s.location_manual;
  o["face_mode"] = s.face_mode;
  o["rotate_min"] = s.rotate_min;
  o["view_secs"] = s.view_secs;
  o["bright_day"] = s.bright_day;
  o["bright_night"] = s.bright_night;
  o["off_start"] = s.off_start;
  o["off_end"] = s.off_end;
  o["red_mode"] = s.red_mode;
  o["clock24"] = s.clock24;
  o["moon_north_up"] = s.moon_north_up;
  o["moon_ring"] = s.moon_ring;
  o["earthshine"] = s.earthshine;
  o["facing_az"] = s.facing_az;
  o["mag_limit"] = s.mag_limit;
  o["const_lines"] = s.const_lines;
  o["const_names"] = s.const_names;
  o["star_names"] = s.star_names;
  o["sky_compass"] = s.sky_compass;
  o["sky_labels"] = s.sky_labels;
  o["sky_cards"] = s.sky_cards;
  o["edge_margin"] = s.edge_margin;
  o["card_margin"] = s.card_margin;
}

void settings_from_json(JsonObjectConst o, sky::Settings &s) {
  auto clampi = [](long v, long lo, long hi) { return v < lo ? lo : (v > hi ? hi : v); };
  if (o["lat"].is<double>()) s.lat = fmax(-90.0, fmin(90.0, o["lat"].as<double>()));
  if (o["lon"].is<double>()) s.lon = fmax(-180.0, fmin(180.0, o["lon"].as<double>()));
  if (o["city"].is<const char *>()) snprintf(s.city, sizeof s.city, "%s", o["city"].as<const char *>());
  if (o["tz_name"].is<const char *>() && sky::posix_tz_for(o["tz_name"].as<const char *>()))
    snprintf(s.tz_name, sizeof s.tz_name, "%s", o["tz_name"].as<const char *>());
  if (o["location_manual"].is<bool>()) {
    s.location_manual = o["location_manual"];
    if (s.location_manual) s.location_set = true;
  }
  if (o["face_mode"].is<int>()) s.face_mode = clampi(o["face_mode"], 0, 3);
  if (o["rotate_min"].is<int>()) s.rotate_min = clampi(o["rotate_min"], 1, 720);
  if (o["view_secs"].is<int>()) s.view_secs = clampi(o["view_secs"], 5, 600);
  if (o["bright_day"].is<int>()) s.bright_day = clampi(o["bright_day"], 1, 100);
  if (o["bright_night"].is<int>()) s.bright_night = clampi(o["bright_night"], 1, 100);
  if (o["off_start"].is<int>()) s.off_start = clampi(o["off_start"], -1, 23);
  if (o["off_end"].is<int>()) s.off_end = clampi(o["off_end"], -1, 23);
  if (o["red_mode"].is<int>()) s.red_mode = clampi(o["red_mode"], 0, 2);
  if (o["clock24"].is<bool>()) s.clock24 = o["clock24"];
  if (o["moon_north_up"].is<bool>()) s.moon_north_up = o["moon_north_up"];
  if (o["moon_ring"].is<bool>()) s.moon_ring = o["moon_ring"];
  if (o["earthshine"].is<int>()) s.earthshine = clampi(o["earthshine"], 0, 100);
  if (o["facing_az"].is<int>()) s.facing_az = (uint16_t)((o["facing_az"].as<int>() % 360 + 360) % 360);
  if (o["mag_limit"].is<float>()) s.mag_limit = fmaxf(1.0f, fminf(6.0f, o["mag_limit"].as<float>()));
  if (o["const_lines"].is<bool>()) s.const_lines = o["const_lines"];
  if (o["const_names"].is<bool>()) s.const_names = o["const_names"];
  if (o["star_names"].is<bool>()) s.star_names = o["star_names"];
  if (o["sky_compass"].is<bool>()) s.sky_compass = o["sky_compass"];
  if (o["sky_labels"].is<bool>()) s.sky_labels = o["sky_labels"];
  if (o["sky_cards"].is<bool>()) s.sky_cards = o["sky_cards"];
  if (o["edge_margin"].is<int>()) s.edge_margin = clampi(o["edge_margin"], 0, 40);
  if (o["card_margin"].is<int>()) s.card_margin = clampi(o["card_margin"], 0, 50);
}

void begin(const Hooks &hooks) {
  g_hooks = hooks;
  static const char *headers[] = {"X-Firmware-Size"};
  g_server.collectHeaders(headers, 1);
  g_server.on("/", HTTP_GET, handle_root);
  g_server.on("/api/scan", HTTP_GET, handle_scan);
  g_server.on("/api/wifi", HTTP_POST, handle_wifi);
  g_server.on("/api/wifi-status", HTTP_GET, handle_wifi_status);
  g_server.on("/api/settings", HTTP_GET, handle_get_settings);
  g_server.on("/api/settings", HTTP_POST, handle_post_settings);
  g_server.on("/api/status", HTTP_GET, handle_status);
  g_server.on("/api/timezones", HTTP_GET, handle_timezones);
  g_server.on("/api/locate", HTTP_POST, handle_locate);
  g_server.on("/api/action", HTTP_POST, handle_action);
  g_server.on("/api/forget-wifi", HTTP_POST, handle_forget);
  g_server.on("/update", HTTP_POST, handle_update_done, handle_update_upload);
  g_server.onNotFound(handle_not_found);
  g_server.begin();
}

void set_setup_mode(bool setup) {
  if (setup == g_setup) return;
  g_setup = setup;
  if (setup) g_dns.start(53, "*", WiFi.softAPIP());
  else g_dns.stop();
}

void loop() {
  if (g_setup) g_dns.processNextRequest();
  g_server.handleClient();
}

}  // namespace web
