# DOOM on a cheap desk clock (ESP8266)

The original DOOM running on an off-the-shelf "Smart Weather Clock": an ESP-12F (ESP8266, ~80 KB of RAM, 4 MB of flash) with a 240x240 ST7789 display. The game runs on the clock's own chip at about 11 frames per second, and the clock still shows the time and the weather.

![Preview (recorded on the PC simulator, same engine code)](docs/preview_simulated.gif)

*Recorded on the PC simulator with an earlier build that used Portuguese labels on the clock bands (SEG = Mon, Nublado = Cloudy). The code in this repository uses English.*

## What it does

- Runs E1M1 of the shareware DOOM on the clock's ESP8266, ~10 fps in game, ~12 fps in menus.
- Shows time and weather in the black bands above and below the game.
- With no controller, it plays by itself (attract mode): invincible, anti-stuck, restarts E1M1 every 4 minutes.
- Optional control from a PC keyboard over the serial cable (`tools/controller.py`).

## How it fits

- **Engine:** [MG21DOOM](https://next-hack.com/index.php/2021/06/12/lets-port-doom-to-an-ikea-tradfri-lamp/) by next-hack, a DOOM port for very low-RAM chips, adapted here to the ESP8266.
- **Memory:** the zone heap gets ~30 KB. Levels, graphics and menus stay in flash and are read on demand. Static RAM is ~50 KB of 80 KB.
- **Wi-Fi and the game don't fit together.** On boot (and every 30 min if nobody is playing), the clock starts in "internet mode": joins the Wi-Fi network already saved in flash, gets the time from the HTTP `Date` header and the weather from the nearest airport's report (METAR), with [Open-Meteo](https://open-meteo.com/) as the fallback, stores both in RTC memory and reboots into DOOM without Wi-Fi.
- **Flash layout:** firmware `0x000000` (≤ 640 KB), engine data cache `0x0A0000–0x0FFFFF`, spare `0x100000`, menu graphics `0x140000`, reduced WAD `0x160000`, updater state `0x3FA000` (see `firmware/include/flash_layout.h`).
- **Stability:** when memory runs short, the renderer reuses structures instead of failing; fatal engine errors reboot straight back into the game (after three in a row it goes through internet mode, so the Wi-Fi updater can still reach it).
- Only E1M1 fits. E1M3 and E1M5 need ~44–53 KB of zone in the simulator; the clock has ~30 KB.

## Hardware

Tested on a "Smart Weather Clock" board marked V1.0 2025/04/03 (a GeekMagic SmallTV-style clone). Other revisions may use different pins.

| Display (ST7789, SPI mode 3, no CS) | GPIO |
|---|---|
| SCK / MOSI | 14 / 13 |
| DC / RST | 0 / 2 |
| Backlight (inverted) | 5 |

Flashing needs a 3.3 V USB-serial adapter soldered to TX, RX, GND and GPIO0 on the ESP-12F (GPIO0 to GND while powering on). Power comes from the clock's own USB-C, not from the adapter.

![Pinout](docs/pinout.jpg)
![USB-serial adapter](docs/usb_serial_adapter.jpg)

**Back up the original flash first** (`esptool read-flash 0 0x400000 backup.bin`). There is no way back without it.

## Build and flash

No game data is included in this repository. You need:

- the shareware `doom1.wad` (your own copy);
- the MG21DOOM source (used here: [gbuzogany/MG21DOOM](https://github.com/gbuzogany/MG21DOOM)), for its converted shareware WAD (`ConvertedSharewareWAD/mg21doom1.wad`) and `mg21wadutil/gbadoom.wad`;
- [PlatformIO](https://platformio.org/) and `pip install esptool pillow pyserial`.

```
cd firmware
pio run
python ../tools/mkwad.py ../../MG21DOOM/ConvertedSharewareWAD/mg21doom1.wad wad_clock.bin E1M1,E1M3,E1M5
python ../tools/mkmenu.py doom1.wad ../../MG21DOOM/mg21wadutil/gbadoom.wad menu_preview.png
python ../tools/flash.py COM7 wad_clock.bin menu_graphics.bin
```

`mkmenu.py` also regenerates `lib/doom/src/menu_graphics.h`. The weather location is set by `LAT`, `LON`, `TZ_OFFSET`, `METAR_STATION` and `METAR_NETWORK` in `firmware/src/info.cpp` (an empty station uses only Open-Meteo, which is a forecast model, not a measurement). The firmware uses the Wi-Fi network the original firmware saved; on a blank chip you need to add credentials yourself.

## Updating over Wi-Fi

After the first serial flash, the clock can be updated without opening it:

```
cd firmware
python ../tools/ota.py --all                       # firmware + wad_clock.bin + menu_graphics.bin
python ../tools/ota.py --firmware .pio/build/clock/firmware.bin
```

The clock looks for the tool only when it goes online (power-on and every 30 minutes), so leave the tool running and unplug/replug the clock. If the broadcast doesn't reach it, add `--host <clock IP>`. Only the PC makes outgoing connections, so no firewall rule is needed.

How it works (`firmware/src/ota.cpp`):

- The firmware is sent gzip-compressed and staged over the engine cache plus the spare area (640 KB). The ESP8266 bootloader (eboot) unpacks it over the old one at the next reboot. The cache is erased afterwards.
- The WAD and menu graphics are written straight to their place. Every part counts only after its MD5, read back from flash, matches.
- If a WAD or menu write is cut, a flag in its own flash sector keeps Doom from starting: the clock stays online, waiting for the tool to finish the job.
- Not covered: losing power during the few seconds eboot copies the firmware, or a new firmware that crashes before reaching internet mode. Both need the serial cable again. Anyone on the local network who runs the tool can flash the clock (there is no password).

**Status:** tested on the real clock: a full update (WAD in about 15 s), and a transfer cut at 40% of the WAD, after which the clock showed "Update incomplete", stayed online and finished on the next run. Not tested: losing power during the update, or the three-crash fallback.

## Clock-only faces (no Doom)

![The three scenes at clear noon, sunset, storm and snow](docs/clock_faces.png)

*Screenshots read from the real clock, showing made-up weather through the demo mode below.*

These builds never start Doom. Wi-Fi stays on, so the weather refreshes every 15 minutes and `ota.py` reaches the clock at any moment, with no replug.

| Build | What it shows |
|---|---|
| `pio run -e show` | Three animated scenes taking turns every 10 s: neon city, desert convoy and ranger gadget |
| `pio run -e cyber` | Only the neon city |
| `pio run -e face` | Time, temperature and weather in Doom's own fonts on black. Needs `tools/mkface.py` and the new `menu_graphics.bin` sent to the clock |

```
cd firmware
pio run -e show
python ../tools/ota.py --firmware .pio/build/show/firmware.bin
```

- The animated scenes follow the real weather and hour: sun and moon, clouds, rain, lightning, fog, snow, headlights at night, the ranger's outfit.
- There is no frame buffer: each line is composed and sent in 32-pixel pieces. Measured on the clock: desert 14-16 fps, ranger 20-23 fps, city 17-18 fps, with about 26 KB of RAM free.
- `python tools/weatherdemo.py <clock IP>` walks the `show` build through eight made-up weathers and prints the frame rates; the clock returns to the real weather by itself.
- `python tools/clockshot.py <clock IP> shot.png` reads the status and a screenshot from the `show` and `cyber` builds. Like the updater, these commands have no password: anyone on the local network can use them.
- All the scene art is original. `tools/mkscenes.py` regenerates `scenes_art.h`; it needs numpy and the vehicle renders, made first with `blender -b --factory-startup -P tools/render_wagon.py -- tools/wagon`.

**Status:** the `show` build has run on the real clock for 3.7 days in a row without a restart (before the airport reports were added). It uses about 95% of the firmware space, so another scene of this size does not fit.

## Controls (optional)

`python tools/controller.py COM7` opens a small window that sends the keyboard state over serial. Arrows/WASD move, Ctrl or Enter fires, Space opens doors, Esc is the menu, Tab is the map, F1 hides the time/weather bands.

## Limitations

- Single level (E1M1), no sound.
- Wi-Fi credentials come from the original firmware's saved config.
- The time/weather font in `src/font10x18.h` was rasterized from Consolas Bold; regenerate it with `tools/mkfont.py` and a font of your choice if that matters to you.

## Credits and license

- DOOM engine: id Software, released under GPL-2.0.
- MG21DOOM port: Nicola Wrachien ([next-hack](https://next-hack.com/)), GPL-2.0. The files in `firmware/lib/doom` are derived from it. Main changes for this hardware: ESP8266 platform layer (`esp_platform.c`, `glue.cpp`, `esp_stack.S`), flash/RAM pointer re-basing, 32-line display blocks, menu graphics at native size, overflow handling that reuses structures instead of halting, attract mode.
- Weather: airport reports through the [Iowa Environmental Mesonet](https://mesonet.agron.iastate.edu/); Open-Meteo.
- This repository is licensed under GPL-2.0 (see `LICENSE`).
- DOOM is a trademark of id Software. The game data (WAD) is not included and is not covered by this license.
