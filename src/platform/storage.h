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
// Boots that ended within a few seconds, for the reset-three-times Wi-Fi reset.
int quick_boots();
void set_quick_boots(int n);

bool link_shown();
void set_link_shown(bool shown);

}  // namespace storage
