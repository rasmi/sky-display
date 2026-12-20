// QR codes for the setup screens.
#pragma once
#include "gfx/fb.h"

namespace sky {

// Draw a QR code for `text`, centred, at most `max_size` pixels wide including a white
// quiet zone. Returns the drawn size in pixels, or 0 if the text could not be encoded.
int draw_qr(Framebuffer &fb, const char *text, int cx, int cy, int max_size);

}  // namespace sky
