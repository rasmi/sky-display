#include "gfx/qr.h"

#include "qrcodegen.h"

namespace sky {

int draw_qr(Framebuffer &fb, const char *text, int cx, int cy, int max_size) {
  static uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(10)];
  static uint8_t tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(10)];
  if (!qrcodegen_encodeText(text, tmp, qr, qrcodegen_Ecc_MEDIUM, 1, 10, qrcodegen_Mask_AUTO, true)) return 0;
  int n = qrcodegen_getSize(qr);
  const int quiet = 2;
  int scale = max_size / (n + 2 * quiet);
  if (scale < 1) return 0;
  int size = (n + 2 * quiet) * scale;
  int x0 = cx - size / 2, y0 = cy - size / 2;
  const uint16_t white = rgb565(255, 255, 255);
  const float rad = scale * 1.5f;  // rounded corners on the white card
  for (int y = 0; y < size; y++) {
    for (int x = 0; x < size; x++) {
      float ex = x < rad ? rad - x : (x > size - 1 - rad ? x - (size - 1 - rad) : 0);
      float ey = y < rad ? rad - y : (y > size - 1 - rad ? y - (size - 1 - rad) : 0);
      if (ex * ex + ey * ey > rad * rad) continue;
      int mx = x / scale - quiet, my = y / scale - quiet;
      bool dark = mx >= 0 && my >= 0 && mx < n && my < n && qrcodegen_getModule(qr, mx, my);
      fb.set(x0 + x, y0 + y, dark ? 0 : white);
    }
  }
  return size;
}

}  // namespace sky
