# Sky display

Firmware for the LilyGo **T-Display S3 AMOLED 1.75"** (466×466 round AMOLED, ESP32-S3) with two faces:

- **Moon**: the current Moon rendered on the device as a lit sphere from NASA's lunar maps, filling the screen, with the right phase, the tilt it has in your sky, libration, earthshine and Earth's shadow during lunar eclipses. An optional ring of text near the rim (off by default) cycles through phase, rise and set times, age, the next full or new Moon and distance; with it on, the Moon shrinks to make room and grows a little at perigee.
- **Sky**: tonight's all-sky chart (zenith in the middle, horizon at the rim) with stars, constellation lines, the Moon at its real phase, and planets drawn as small discs that look like themselves (Jupiter's belts and moons, Saturn's rings at their real tilt, the phase of Venus) so they need no labels. Labels and compass letters are optional and off by default, and constellation lines can be turned off. After the chart come a card for each planet that is up tonight and highlights (close pairs, oppositions, lunar eclipses, meteor shower peaks).

By default the display shows the Sky from about half an hour after sunset until sunrise and the Moon during the day. Everything is set from a phone.

| Moon | Sky | Planet card | First setup |
|---|---|---|---|
| ![Moon](docs/images/moon.png) | ![Sky](docs/images/sky.png) | ![Saturn](docs/images/card_saturn.png) | ![Setup](docs/images/setup_wifi.png) |

These are output from the desktop preview tool, which runs the same drawing code as the firmware.

## Using it

1. **First boot** shows a Wi-Fi QR code. Scan it with the phone camera to join the display's own hotspot (`MoonDisplay-XXXX`); a setup page opens where you pick your home network.
2. The display restarts, joins your Wi-Fi and shows a second QR code that opens its **settings page** (also at `http://moon.local` on most phones and computers).
3. Time comes from the internet (and is kept in the board's clock chip through outages). Location and time zone are guessed from your internet address; check the map pin on the settings page and search for your town if it is off.

Settings page: which face to show and when, view length, day and night brightness, off hours, red night light, 12 or 24 hour clock, Moon orientation (as in your sky or north up), Moon text ring, compass letters, chart labels, earthshine, which way the screen faces (so the chart's bottom edge matches the horizon in front of it), faintest stars, constellation lines and names, firmware updates over Wi-Fi, and "show Moon / Sky / next view now" buttons.

**Resetting Wi-Fi:** press the reset button on the back (or unplug and replug) three times in a row, each within a few seconds of the screen coming on. The display forgets its network and shows the setup QR code again. "Forget Wi-Fi" on the settings page does the same. A tap on the screen shows the next view, if the touch panel registers through the lens.

The whole image shifts by a few pixels every three minutes to spread AMOLED wear.

## Building

The `./dev` script does everything. It needs [uv](https://docs.astral.sh/uv/) (`brew install uv`), which keeps PlatformIO, numpy and Pillow in a project-local environment pinned by `pyproject.toml` and `uv.lock`; nothing is installed globally.

```sh
./dev flash            # build, flash over USB, then show the serial log
./dev update           # build and install over Wi-Fi (or: ./dev update 192.168.1.42)
./dev build            # build only
./dev monitor          # serial log at 115200
./dev preview          # render every screen to preview-out/
./dev assets           # regenerate assets/generated
```

If a USB flash cannot connect, unplug and replug the board while `./dev flash` retries.

The underlying commands are `uv run pio run`, `uv run pio run -t upload` and `uv run pio device monitor`. The project uses PlatformIO's `espressif32@9.0.0` platform (Arduino core 4) and Arduino_GFX 1.7.0's CO5300 driver.

### Desktop preview

The renderer, sky chart, text, astronomy and scheduling code in `lib/skycore` is plain C++ and also builds on a desktop. The preview tool writes a PNG of every screen for any time and place:

```sh
./dev preview --time 2026-12-21T03:00:00Z --lat 40.71 --lon -74.01 --tz America/New_York
```

Options: `--facing <degrees>`, `--clock24 1`, `--names 1` (constellation names), `--ring 1` (Moon text ring), `--compass 1` (compass letters), `--labels 1` (chart labels), `--lines 0` (no constellation lines).

### Regenerating assets

The files in `assets/generated/` are committed. Rebuild them after changing a source file or a tool:

```sh
./dev assets
```

That runs `tools/make_moon_maps.py` (NASA maps to `moon_albedo.bin` and `moon_slope.bin`), `make_star_data.py` (d3-celestial to `sky_data.h`), `make_fonts.py` (Inter to `fonts.h`) and `make_tz_table.py` (`tz_table.h`).

`tools/embed_web.py` gzips `web/` into the firmware on every build.

## Layout

```
platformio.ini, partitions.csv   board, libraries, 16 MB flash with two OTA slots
src/main.cpp                     boot, Wi-Fi, time, screens, push to the panel
src/platform/                    display, RTC, NVS settings, button/touch, IP location, web server + OTA
lib/skycore/src/                 portable core
  astro/                         Astronomy Engine wrapper, time zones
  gfx/                           framebuffer, dithering, anti-aliased shapes, text on arcs, QR codes
  faces/moon/                    Moon and planet sphere renderer, Moon face
  faces/sky/                     all-sky chart, planet cards, highlights
  app/                           settings, face scheduler, setup screens
lib/astronomy, lib/qrcodegen     vendored libraries
assets/source/                   original data (NASA maps, catalogs, font, time zones)
assets/generated/                what the tools make from them
tools/                           asset scripts and the desktop preview
web/                             setup and settings pages
```

## Status

The firmware builds and every screen renders correctly in the desktop preview. It has not yet run on the hardware, so expect to check panel bring-up (CO5300 column offset 6), brightness levels, how much of the rim is readable through the dome lens, and whether touch works through it.

## Credits and licences

The code is MIT licensed (see `LICENSE`). It includes or uses:

- [NASA SVS CGI Moon Kit](https://svs.gsfc.nasa.gov/4720): LRO colour and LOLA elevation maps, public domain.
- [Astronomy Engine](https://github.com/cosinekitty/astronomy) by Don Cross, MIT.
- [d3-celestial](https://github.com/ofrohn/d3-celestial) star, constellation and star-name data by Olaf Frohn, BSD 3-Clause.
- [Inter](https://rsms.me/inter/) by Rasmus Andersson, SIL Open Font Licence 1.1 (rasterised into bitmap fonts).
- [QR Code generator library](https://www.nayuki.io/page/qr-code-generator-library) by Project Nayuki, MIT.
- [posix_tz_db](https://github.com/nayarsystems/posix_tz_db) time zone table, MIT.
- [Arduino_GFX](https://github.com/moononournation/Arduino_GFX) and [ArduinoJson](https://arduinojson.org/), fetched by PlatformIO.
- Location lookup by [ip-api.com](https://ip-api.com/) (free for non-commercial use); city search on the settings page by OpenStreetMap Nominatim.
