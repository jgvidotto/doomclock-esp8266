# DOOM on a cheap desk clock (ESP8266)

The original DOOM running on an off-the-shelf "Smart Weather Clock": an ESP-12F (ESP8266, ~80 KB of RAM, 4 MB of flash) with a 240x240 ST7789 display. The game runs on the clock's own chip at about 11 frames per second, and the clock still shows the time and the weather.

![Preview (recorded on the PC simulator, same engine code)](docs/preview_simulated.gif)

*Português mais abaixo.*

## What it does

- Runs E1M1 of the shareware DOOM on the clock's ESP8266, ~10 fps in game, ~12 fps in menus.
- Shows time and weather in the black bands above and below the game.
- With no controller, it plays by itself (attract mode): invincible, anti-stuck, restarts E1M1 every 4 minutes.
- Optional control from a PC keyboard over the serial cable (`tools/controle.py`).

## How it fits

- **Engine:** [MG21DOOM](https://next-hack.com/index.php/2021/06/12/lets-port-doom-to-an-ikea-tradfri-lamp/) by next-hack, a DOOM port for very low-RAM chips, adapted here to the ESP8266.
- **Memory:** the zone heap gets ~30 KB. Levels, graphics and menus stay in flash and are read on demand. Static RAM is ~50 KB of 80 KB.
- **Wi-Fi and the game don't fit together.** On boot (and every 30 min if nobody is playing), the clock starts in "internet mode": joins the Wi-Fi network already saved in flash, gets the time from the HTTP `Date` header and the weather from [Open-Meteo](https://open-meteo.com/), stores both in RTC memory and reboots into DOOM without Wi-Fi.
- **Flash layout:** firmware `0x000000` (≤ 640 KB), engine data cache `0x0A0000–0x0FFFFF`, reduced WAD `0x100000`, menu graphics `0x3A0000`.
- **Stability:** when memory runs short, the renderer reuses structures instead of failing; fatal engine errors reboot straight back into the game.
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
python ../tools/mkwad.py ../../MG21DOOM/ConvertedSharewareWAD/mg21doom1.wad wad_relogio.bin E1M1,E1M3,E1M5
python ../tools/mkmenu.py doom1.wad ../../MG21DOOM/mg21wadutil/gbadoom.wad menu_preview.png
python ../tools/flash.py COM7 wad_relogio.bin menu_figuras.bin
```

`mkmenu.py` also regenerates `lib/doom/src/menu_figuras.h`. The weather location is set by `LAT`, `LON` and `TZ_OFFSET` in `firmware/src/info.cpp`. The firmware uses the Wi-Fi network the original firmware saved; on a blank chip you need to add credentials yourself.

## Controls (optional)

`python tools/controle.py COM7` opens a small window that sends the keyboard state over serial. Arrows/WASD move, Ctrl or Enter fires, Space opens doors, Esc is the menu, Tab is the map, F1 hides the time/weather bands.

## Limitations

- Single level (E1M1), no sound.
- Wi-Fi credentials come from the original firmware's saved config.
- The time/weather font in `src/font10x18.h` was rasterized from Consolas Bold; regenerate it with `tools/mkfont.py` and a font of your choice if that matters to you.

## Credits and license

- DOOM engine: id Software, released under GPL-2.0.
- MG21DOOM port: Nicola Wrachien ([next-hack](https://next-hack.com/)), GPL-2.0. The files in `firmware/lib/doom` are derived from it. Main changes for this hardware: ESP8266 platform layer (`esp_platform.c`, `glue.cpp`, `esp_stack.S`), flash/RAM pointer re-basing, 32-line display blocks, menu graphics at native size, overflow handling that reuses structures instead of halting, attract mode.
- Weather: Open-Meteo.
- This repository is licensed under GPL-2.0 (see `LICENSE`).
- DOOM is a trademark of id Software. The game data (WAD) is not included and is not covered by this license.

---

## Português

DOOM original rodando num "Smart Weather Clock" comum: ESP-12F (ESP8266, ~80 KB de RAM, 4 MB de flash) com tela ST7789 de 240x240. O jogo roda no próprio chip, a uns 11 quadros por segundo, e o relógio continua mostrando hora e clima.

- Motor: MG21DOOM, da next-hack, adaptado para o ESP8266.
- O jogo tem ~30 KB de zona. Fases, gráficos e menu ficam na flash e são lidos sob demanda.
- Wi-Fi e jogo não cabem juntos: ao ligar, o relógio conecta na rede salva, busca hora e clima, guarda na memória do RTC e reinicia direto no DOOM, sem Wi-Fi.
- Sem controle, entra em modo demonstração e joga sozinho.
- Só o E1M1 cabe na memória.

Para compilar e gravar, siga a seção "Build and flash" acima. Faça backup da flash original antes de gravar. O repositório não traz o WAD do DOOM: use a sua cópia do `doom1.wad` shareware e o WAD convertido do repositório MG21DOOM.
