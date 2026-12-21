// Moon phase and night sky display for the LilyGo T-Display S3 AMOLED 1.75".
//
// Boot -> Wi-Fi (hotspot + QR setup on first boot) -> time (NTP, kept in the RTC) and
// location (IP lookup) -> the App draws the Moon or Sky face; the platform pushes frames,
// sets brightness and handles the button, touch and the settings web page.
#include <Arduino.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include <Wire.h>
#include <esp_mac.h>
#include <esp_sntp.h>

#include "app/app.h"
#include "app/screens.h"
#include "astro/tz.h"
#include "core/assets.h"
#include "platform/board.h"
#include "platform/display.h"
#include "platform/geo.h"
#include "platform/input.h"
#include "platform/rtc.h"
#include "platform/storage.h"
#include "platform/web.h"

#ifndef FW_VERSION
#define FW_VERSION "dev"
#endif

// Astronomy Engine recurses and uses doubles freely; give the loop task room.
SET_LOOP_TASK_STACK_SIZE(32 * 1024);

// NASA lunar textures linked into flash by board_build.embed_files.
extern const uint8_t moon_albedo_bin[] asm("_binary_assets_generated_moon_albedo_bin_start");
extern const uint8_t moon_slope_bin[] asm("_binary_assets_generated_moon_slope_bin_start");

namespace {

const char *kHostName = "moon";
const time_t kMinValidTime = 1735689600;   // 2025-01-01: anything earlier means the clock is unset
const uint32_t kConnectTimeoutMs = 25000;
const uint32_t kLinkShowMs = 5 * 60 * 1000;
// Restarting (reset button or unplugging) this many times, each within kQuickBootMs of
// starting, forgets the Wi-Fi network. The board has no other button for it.
const int kQuickBootsToReset = 3;
const uint32_t kQuickBootMs = 8000;

const uint32_t kSavedRetryMs = 60000;   // after the saved network failed, try it again this often

enum class Screen { None, SetupWifi, Connecting, Link, WaitTime, App, Message, Ota };

sky::App app;
sky::Settings settings;
sky::Framebuffer frame, scratch, out;   // owned by the render task
sky::Framebuffer ui;                     // the loop's own screens (setup, messages, updates)

// The faces render in their own task: the astronomy and drawing take seconds on this chip, and
// the web page and touch must not wait for them. The loop talks to it only through this mailbox
// and the snapshot, each guarded by app_lock and held just long enough to copy.
SemaphoreHandle_t app_lock;
SemaphoreHandle_t panel_lock;   // one writer to the panel at a time
struct Mailbox {
  bool has_settings = false;
  sky::Settings settings;
  int next_views = 0;
  int show_face = -1;           // -1 none, else a sky::Face for a temporary override
  bool clear_override = false;
  bool invalidate = false;
} mail;
struct Snapshot {
  bool face_moon = true;
  char view[48] = "";
  double sun_alt = 0;
  int brightness = 60;
  char moon_phase[24] = "";
  double moon_illum = 0;
} snap;
volatile bool app_active = false;   // the loop wants the faces on the panel

Screen screen = Screen::None;
char ap_ssid[32], ap_pass[16];
char sta_ssid[33], sta_pass[65];
bool have_creds = false;
bool ap_running = false;
bool connected = false;
bool ntp_synced = false;

// Joining a network. The setup page's network is tried while the hotspot stays up, and saved only
// once it works, so a wrong password is reported instead of silently saved.
enum class Join { Idle, Trying, Ok, Failed };
Join join_state = Join::Idle;
bool join_is_test = false;   // a network typed on the setup page, not the saved one
char join_ssid[33], join_pass[65];
uint32_t join_started = 0, join_retry_at = 0, saved_retry_at = 0;
int join_attempts = 0;
char join_error[40] = "", join_detail[120] = "", join_error_ssid[33] = "";
volatile uint8_t sta_reason = 0;   // set by the Wi-Fi event task
volatile bool sta_dropped = false;
uint32_t screen_drawn_at = 0;
uint32_t link_until = 0;
uint32_t message_until = 0;
char message_title[40], message_detail[64];
uint32_t restart_at = 0;
int ota_percent = -2;   // -2: no update running
time_t rtc_written = 0;
bool located = false;
uint32_t locate_retry_at = 0;
bool quick_boot_cleared = false;

sky::Framebuffer alloc_frame() {
  sky::Framebuffer fb;
  fb.w = board::kWidth;
  fb.h = board::kHeight;
  fb.px = (uint16_t *)ps_malloc(fb.w * fb.h * 2);
  if (!fb.px) {
    Serial.println("PSRAM allocation failed");
    while (true) delay(1000);
  }
  fb.clear();
  return fb;
}

// Pushes the loop's own screen (ui), taking the panel from the faces.
void push_ui() {
  app_active = false;
  xSemaphoreTake(panel_lock, portMAX_DELAY);
  display::push(ui.px);
  xSemaphoreGive(panel_lock);
}

void set_panel_brightness(int pct) {
  static int last = -1;
  if (pct == last) return;
  last = pct;
  display::set_brightness(pct);
}

template <typename F> void with_mail(F f) {
  xSemaphoreTake(app_lock, portMAX_DELAY);
  f(mail);
  xSemaphoreGive(app_lock);
}

void render_task(void *) {
  int shown_dx = 0, shown_dy = 0;
  bool was_active = false;
  for (;;) {
    Mailbox m;
    xSemaphoreTake(app_lock, portMAX_DELAY);
    m = mail;
    mail = Mailbox();
    xSemaphoreGive(app_lock);

    time_t now = time(nullptr);
    if (m.has_settings) app.set_settings(m.settings);
    for (int i = 0; i < m.next_views; i++) app.next_view();
    if (m.show_face >= 0) app.show_face((sky::Face)m.show_face, now);
    if (m.clear_override) app.clear_override();
    bool active = app_active;
    bool came_back = active && !was_active;
    if (m.invalidate || came_back) app.invalidate();
    was_active = active;
    if (!active || now < kMinValidTime) {
      vTaskDelay(pdMS_TO_TICKS(50));
      continue;
    }

    uint32_t t0 = millis();
    bool drew = app.update(now);
    uint32_t took = millis() - t0;
    if (took > 1000) Serial.printf("Drew %s in %u ms\n", app.view_name(), (unsigned)took);
    int dx, dy;
    app.pixel_shift(now, dx, dy);
    int bright = app.brightness(now);

    xSemaphoreTake(app_lock, portMAX_DELAY);
    snap.face_moon = app.face() == sky::Face::Moon;
    snprintf(snap.view, sizeof snap.view, "%s", app.view_name());
    snap.sun_alt = app.sun_alt();
    snap.brightness = bright;
    snprintf(snap.moon_phase, sizeof snap.moon_phase, "%s", app.moon().phase_name);
    snap.moon_illum = app.moon().illum;
    xSemaphoreGive(app_lock);

    xSemaphoreTake(panel_lock, portMAX_DELAY);
    if (app_active) {   // the loop may have taken the panel while this frame was drawing
      if (drew || came_back || dx != shown_dx || dy != shown_dy) {
        sky::copy_shifted(frame, out, dx, dy);
        display::push(out.px);
        shown_dx = dx;
        shown_dy = dy;
      }
      set_panel_brightness(bright);
    } else {
      was_active = false;   // push again when the faces come back
    }
    xSemaphoreGive(panel_lock);
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

void show_message(const char *title, const char *detail, uint32_t ms) {
  snprintf(message_title, sizeof message_title, "%s", title);
  snprintf(message_detail, sizeof message_detail, "%s", detail ? detail : "");
  message_until = millis() + ms;
  screen = Screen::None;   // force a redraw
}

void restart_soon(uint32_t ms) { restart_at = millis() + ms; }

void apply_settings(const sky::Settings &s, bool save) {
  settings = s;
  if (save) storage::save_settings(settings);
  with_mail([&](Mailbox &m) {
    m.settings = settings;
    m.has_settings = true;
  });
  const char *tz = sky::posix_tz_for(settings.tz_name);
  if (connected) configTzTime(tz ? tz : "UTC0", "pool.ntp.org", "time.google.com", "time.cloudflare.com");
}

bool locate_now() {
  sky::Settings s = settings;
  if (!geo::locate_by_ip(s)) return false;
  s.location_manual = false;
  apply_settings(s, true);
  located = true;
  return true;
}

void start_hotspot();

enum class Why { Other, Password, NotFound };

Why classify(uint8_t reason) {
  switch (reason) {
    case WIFI_REASON_AUTH_EXPIRE:
    case WIFI_REASON_MIC_FAILURE:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_802_1X_AUTH_FAILED:
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_HANDSHAKE_TIMEOUT: return Why::Password;
    case WIFI_REASON_NO_AP_FOUND:
    case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
    case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD:
    case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD: return Why::NotFound;
    default: return Why::Other;
  }
}

void join_start(const char *ssid, const char *pass, bool test) {
  snprintf(join_ssid, sizeof join_ssid, "%s", ssid);
  snprintf(join_pass, sizeof join_pass, "%s", pass);
  join_is_test = test;
  join_state = Join::Trying;
  join_attempts = 1;
  join_started = millis();
  join_retry_at = 0;
  sta_reason = 0;
  sta_dropped = false;
  WiFi.setAutoReconnect(false);   // retries are counted here, to tell why it fails
  if (ap_running) WiFi.mode(WIFI_AP_STA);
  WiFi.begin(join_ssid, join_pass);
  Serial.printf("Joining %s\n", join_ssid);
  screen = Screen::None;
}

void join_fail(uint8_t reason) {
  WiFi.disconnect();   // stop trying; the hotspot stays up
  Why why = classify(reason);
  snprintf(join_error_ssid, sizeof join_error_ssid, "%s", join_ssid);
  if (why == Why::Password) {
    snprintf(join_error, sizeof join_error, "Wrong password");
    snprintf(join_detail, sizeof join_detail, "Check the password for %s and try again.", join_ssid);
  } else if (why == Why::NotFound) {
    snprintf(join_error, sizeof join_error, "Network not found");
    snprintf(join_detail, sizeof join_detail,
             "Could not find %s. Check the name; the display only works with 2.4 GHz Wi-Fi.", join_ssid);
  } else {
    snprintf(join_error, sizeof join_error, "Could not connect");
    snprintf(join_detail, sizeof join_detail,
             "%s did not answer. Move the display closer to the router and try again.", join_ssid);
  }
  Serial.printf("Could not join %s: %s (reason %d)\n", join_ssid, join_error, reason);
  join_state = Join::Failed;
  screen = Screen::None;   // redraw with the error
  if (!join_is_test) {
    // The saved network failed at start-up: open the hotspot so it can be changed, and keep
    // trying the saved one now and then in case the router was just down.
    if (!ap_running) start_hotspot();
    saved_retry_at = millis() + kSavedRetryMs;
  }
}

void join_poll(uint32_t ms) {
  bool dropped = sta_dropped;
  sta_dropped = false;
  if (join_state != Join::Trying) return;
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("Joined %s\n", join_ssid);
    join_error[0] = 0;
    if (join_is_test) {
      // Save it and restart into normal mode a few seconds later, so the setup page can see it worked.
      join_state = Join::Ok;
      storage::save_wifi(join_ssid, join_pass);
      show_message("Connected", join_ssid, 10000);
      restart_soon(5000);
    } else {
      join_state = Join::Idle;
      WiFi.setAutoReconnect(true);
    }
    return;
  }
  if (dropped) {
    uint8_t reason = sta_reason;
    Why why = classify(reason);
    if ((why == Why::Password && join_attempts >= 2) || (why == Why::NotFound && join_attempts >= 3)) {
      join_fail(reason);
      return;
    }
    join_retry_at = ms + 1000;
  }
  if (ms - join_started > kConnectTimeoutMs) {
    join_fail(sta_reason);
    return;
  }
  if (join_retry_at && (int32_t)(ms - join_retry_at) >= 0) {
    join_retry_at = 0;
    join_attempts++;
    WiFi.disconnect();   // the driver may still be mid-attempt; start clean
    WiFi.begin(join_ssid, join_pass);
  }
}

void fill_wifi_status(JsonObject o) {
  static const char *names[] = {"idle", "trying", "ok", "failed"};
  o["state"] = names[(int)join_state];
  o["test"] = join_is_test;
  o["ssid"] = join_state == Join::Failed ? join_error_ssid : join_ssid;
  if (join_state == Join::Failed) {
    o["error"] = join_error;
    o["detail"] = join_detail;
  }
  if (join_state == Join::Trying) o["elapsed_ms"] = millis() - join_started;
  o["timeout_ms"] = kConnectTimeoutMs;
  if (join_state == Join::Ok) o["ip"] = WiFi.localIP().toString();
}

void start_hotspot() {
  WiFi.mode(have_creds ? WIFI_AP_STA : WIFI_AP);
  WiFi.softAP(ap_ssid, ap_pass);
  ap_running = true;
  web::set_setup_mode(true);
  Serial.printf("Hotspot %s / %s at %s\n", ap_ssid, ap_pass, WiFi.softAPIP().toString().c_str());
}

void stop_hotspot() {
  if (!ap_running) return;
  web::set_setup_mode(false);
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  ap_running = false;
}

void on_connected() {
  connected = true;
  stop_hotspot();
  Serial.printf("Wi-Fi connected, IP %s\n", WiFi.localIP().toString().c_str());
  MDNS.begin(kHostName);
  MDNS.addService("http", "tcp", 80);
  const char *tz = sky::posix_tz_for(settings.tz_name);
  configTzTime(tz ? tz : "UTC0", "pool.ntp.org", "time.google.com", "time.cloudflare.com");
  if (!storage::link_shown()) link_until = millis() + kLinkShowMs;
  if (!settings.location_manual && !located) {
    if (!locate_now()) locate_retry_at = millis() + 60000;
  }
}

void fill_status(JsonObject o) {
  time_t now = time(nullptr);
  char buf[32];
  o["version"] = FW_VERSION;
  o["time_valid"] = now > kMinValidTime;
  o["utc"] = (long long)now;
  sky::fmt_time(buf, sizeof buf, now, settings.clock24);
  o["local_time"] = buf;
  o["ntp_synced"] = ntp_synced;
  Snapshot sn;
  xSemaphoreTake(app_lock, portMAX_DELAY);
  sn = snap;
  xSemaphoreGive(app_lock);
  o["face"] = sn.face_moon ? "moon" : "sky";
  o["view"] = sn.view;
  o["sun_alt"] = sn.sun_alt;
  o["brightness"] = sn.brightness;
  o["moon_phase"] = sn.moon_phase;
  o["moon_illum"] = sn.moon_illum;
  o["battery_mv"] = analogReadMilliVolts(board::BATTERY_ADC) * 2;
  o["ssid"] = WiFi.SSID();
  o["rssi"] = WiFi.RSSI();
  o["ip"] = WiFi.localIP().toString();
  o["uptime_s"] = millis() / 1000;
  o["heap_free"] = ESP.getFreeHeap();
  o["psram_free"] = ESP.getFreePsram();
}

void do_action(const String &what) {
  if (what == "next") with_mail([](Mailbox &m) { m.next_views++; });
  else if (what == "moon") with_mail([](Mailbox &m) { m.show_face = (int)sky::Face::Moon; });
  else if (what == "sky") with_mail([](Mailbox &m) { m.show_face = (int)sky::Face::Sky; });
  else if (what == "auto") with_mail([](Mailbox &m) { m.clear_override = true; });
  else if (what == "link") link_until = millis() + 120000;
  else if (what == "restart") restart_soon(500);
}

void setup_web() {
  web::Hooks h;
  h.get_settings = [] {
    // The phone has opened the settings page: the link QR has done its job.
    if (link_until) {
      link_until = 0;
      storage::set_link_shown(true);
    }
    return settings;
  };
  h.apply_settings = [](const sky::Settings &s) { apply_settings(s, true); };
  h.fill_status = fill_status;
  h.locate = locate_now;
  h.action = do_action;
  h.join_wifi = [](const String &ssid, const String &pass) {
    message_until = 0;
    join_start(ssid.c_str(), pass.c_str(), true);
  };
  h.wifi_status = fill_wifi_status;
  h.forget_wifi = [] {
    storage::forget_wifi();
    show_message("Wi-Fi forgotten", "Restarting", 10000);
    restart_soon(1500);
  };
  h.ota_progress = [](int pct) {
    ota_percent = pct;
    if (pct < 0) {
      ota_percent = -2;
      show_message("Update failed", "", 5000);
    } else {
      sky::draw_progress(ui, "Updating", pct / 100.0f);
      push_ui();
      screen = Screen::Ota;
    }
  };
  web::begin(h);
}

void make_hotspot_credentials() {
  uint8_t mac[6];
  esp_efuse_mac_get_default(mac);   // the factory MAC: readable whatever state Wi-Fi is in
  snprintf(ap_ssid, sizeof ap_ssid, "MoonDisplay-%02X%02X", mac[4], mac[5]);
  const char *alphabet = "abcdefghjkmnpqrstuvwxyz23456789";   // no look-alike characters
  for (int i = 0; i < 8; i++) ap_pass[i] = alphabet[esp_random() % 31];
  ap_pass[8] = 0;
}

void draw_screen(Screen s) {
  char url[40];
  switch (s) {
    case Screen::SetupWifi: sky::draw_setup_wifi(ui, ap_ssid, ap_pass, join_error); break;
    case Screen::Connecting:
      sky::draw_progress(ui, "Joining Wi-Fi", (millis() - join_started) / (float)kConnectTimeoutMs, join_ssid);
      break;
    case Screen::Link:
      snprintf(url, sizeof url, "http://%s/", WiFi.localIP().toString().c_str());
      sky::draw_setup_link(ui, url, "moon.local");
      break;
    case Screen::WaitTime: sky::draw_message(ui, "Setting the clock", ""); break;
    case Screen::Message: sky::draw_message(ui, message_title, message_detail); break;
    default: return;
  }
  push_ui();
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(100);
  Serial.printf("\nSky display %s\n", FW_VERSION);

  frame = alloc_frame();
  scratch = alloc_frame();
  out = alloc_frame();
  ui = alloc_frame();
  app_lock = xSemaphoreCreateMutex();
  panel_lock = xSemaphoreCreateMutex();
  sky::set_moon_maps(moon_albedo_bin, (const int8_t *)moon_slope_bin);

  if (!display::begin()) Serial.println("Display init failed");
  Wire.begin(board::I2C_SDA, board::I2C_SCL);
  input::begin();
  storage::begin();

  int quick = storage::quick_boots() + 1;
  if (quick >= kQuickBootsToReset) {
    Serial.println("Restarted three times quickly: forgetting Wi-Fi");
    storage::forget_wifi();
    storage::set_quick_boots(0);
    show_message("Wi-Fi reset", "Scan the code to set up", 4000);
  } else {
    storage::set_quick_boots(quick);
  }

  settings = storage::load_settings();
  app.begin(frame, scratch);
  apply_settings(settings, false);

  if (rtc::begin()) {
    time_t t = rtc::read();
    if (t > kMinValidTime) {
      struct timeval tv = {t, 0};
      settimeofday(&tv, nullptr);
      Serial.println("Time restored from the RTC");
    }
  }
  sntp_set_time_sync_notification_cb([](struct timeval *) { ntp_synced = true; });

  // Wi-Fi must be started before anything opens a socket (the web server, mDNS), and before
  // the MAC address used in the hotspot name can be read.
  WiFi.setHostname(kHostName);
  WiFi.setMinSecurity(WIFI_AUTH_OPEN);   // also join open and WPA networks, not only WPA2 and up
  WiFi.onEvent(
      [](arduino_event_id_t, arduino_event_info_t info) {
        uint8_t reason = info.wifi_sta_disconnected.reason;
        if (reason == WIFI_REASON_ASSOC_LEAVE) return;   // we disconnected on purpose
        sta_reason = reason;
        sta_dropped = true;
      },
      ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  have_creds = storage::load_wifi(sta_ssid, sizeof sta_ssid, sta_pass, sizeof sta_pass);
  WiFi.mode(have_creds ? WIFI_STA : WIFI_AP);
  make_hotspot_credentials();
  if (have_creds) {
    join_start(sta_ssid, sta_pass, false);
  } else {
    start_hotspot();
  }
  setup_web();
  // On the loop's core, one step below it: it draws whenever the loop is waiting, and the loop
  // (web page, touch) always goes first. (At idle priority it shared the core with the idle task
  // and drew at half speed.)
  vTaskPrioritySet(nullptr, 2);
  xTaskCreatePinnedToCore(render_task, "render", 16384, nullptr, 1, nullptr, ARDUINO_RUNNING_CORE);
}

void loop() {
  web::loop();
  uint32_t ms = millis();
  time_t now = time(nullptr);
  bool time_ok = now > kMinValidTime;

  if (restart_at && (int32_t)(ms - restart_at) >= 0) ESP.restart();
  if (!quick_boot_cleared && ms > kQuickBootMs) {
    storage::set_quick_boots(0);
    quick_boot_cleared = true;
  }

  // Wi-Fi state.
  join_poll(ms);
  if (have_creds && !connected && join_state == Join::Failed && saved_retry_at &&
      (int32_t)(ms - saved_retry_at) >= 0) {
    // Only while nobody is on the hotspot: trying makes it hop channels.
    if (WiFi.softAPgetStationNum() == 0) join_start(sta_ssid, sta_pass, false);
    else saved_retry_at = ms + kSavedRetryMs;
  }
  bool up = WiFi.status() == WL_CONNECTED;
  if (up && !connected && !join_is_test) on_connected();
  if (!up && connected) connected = false;   // auto-reconnect handles it; the RTC keeps time
  if (connected && !located && !settings.location_manual && locate_retry_at && (int32_t)(ms - locate_retry_at) >= 0) {
    if (!locate_now()) locate_retry_at = ms + 10 * 60000;
  }
  if (link_until && (int32_t)(ms - link_until) >= 0) {
    link_until = 0;
    storage::set_link_shown(true);
  }

  // Keep the RTC in step with NTP, at most every six hours.
  if (ntp_synced && time_ok && now - rtc_written > 6 * 3600) {
    rtc::write(now);
    rtc_written = now;
  }

  // Button and touch.
  switch (input::poll()) {
    case input::Event::Tap:
      if (screen == Screen::Link) {
        link_until = 0;
        storage::set_link_shown(true);
      } else {
        with_mail([](Mailbox &m) { m.next_views++; });
      }
      break;
    case input::Event::LongPress:
      storage::forget_wifi();
      show_message("Wi-Fi reset", "Restarting", 10000);
      restart_soon(1500);
      break;
    default: break;
  }
  if (input::holding() && !restart_at) {
    if (screen != Screen::Message) show_message("Keep holding", "to reset Wi-Fi", 400);
    else message_until = ms + 400;
  }

  // Pick the screen.
  Screen want;
  if (ota_percent != -2) want = Screen::Ota;
  else if (message_until && (int32_t)(message_until - ms) > 0) want = Screen::Message;
  else if (join_is_test && join_state == Join::Trying) want = Screen::Connecting;
  else if (!have_creds) want = Screen::SetupWifi;
  else if (connected && link_until) want = Screen::Link;
  else if (!time_ok) want = connected ? Screen::WaitTime : ap_running ? Screen::SetupWifi : Screen::Connecting;
  else want = Screen::App;

  if (want == Screen::App) {
    app_active = true;   // the render task takes the panel
  } else {
    bool animate = want == Screen::Connecting && ms - screen_drawn_at > 300;
    if ((want != screen || animate) && want != Screen::Ota) {
      draw_screen(want);
      screen_drawn_at = ms;
    }
    if (want != Screen::Ota) {
      xSemaphoreTake(panel_lock, portMAX_DELAY);
      set_panel_brightness(60);
      xSemaphoreGive(panel_lock);
    }
  }
  screen = want;
  delay(20);
}
