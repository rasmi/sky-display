// Setup and status screens shown by the platform layer.
#pragma once
#include "gfx/fb.h"

namespace sky {

// First boot: a Wi-Fi QR code that joins the device's own hotspot.
void draw_setup_wifi(Framebuffer &fb, const char *ssid, const char *password);
// After joining Wi-Fi: a QR code that opens the settings page.
void draw_setup_link(Framebuffer &fb, const char *url, const char *host_name);
// A short status message, such as "Connecting to Wi-Fi".
void draw_message(Framebuffer &fb, const char *title, const char *detail);
// A progress ring (firmware updates).
void draw_progress(Framebuffer &fb, const char *title, float fraction);

}  // namespace sky
