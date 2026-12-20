// Settings and Wi-Fi credentials in NVS (the flash key-value store).
#pragma once
#include "app/settings.h"

namespace storage {

void begin();
sky::Settings load_settings();
void save_settings(const sky::Settings &s);

bool load_wifi(char *ssid, int ssid_len, char *pass, int pass_len);
void save_wifi(const char *ssid, const char *pass);
void forget_wifi();

// Set once the phone has been shown the settings link after first setup.
bool link_shown();
void set_link_shown(bool shown);

}  // namespace storage
