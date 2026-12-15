# Flashes everything to the clock over serial: firmware, blank cache/staging area, menu graphics, WAD,
# and a blank updater state sector. Addresses: firmware/include/flash_layout.h.
# Usage (inside firmware/, after "pio run", mkwad.py and mkmenu.py):
#   python ../tools/flash.py COM7 wad_clock.bin menu_graphics.bin
# The clock must be in flashing mode (GPIO0 to GND at power-on). Requires: pip install esptool
# After this first serial flash, later updates can go over Wi-Fi with tools/ota.py.
import subprocess, sys

port, wad, menu = sys.argv[1], sys.argv[2], sys.argv[3]
blank = 'blank_cache.bin'
open(blank, 'wb').write(b'\xff' * 0xA0000)        # 0x0A0000..0x13FFFF: engine cache + update staging, starts erased
state = 'blank_state.bin'
open(state, 'wb').write(b'\xff' * 0x1000)         # 0x3FA000: no update pending

subprocess.run([sys.executable, '-m', 'esptool', '--port', port, '--baud', '460800', 'write-flash',
                '--flash-mode', 'qio', '--flash-freq', '80m',
                '0x000000', '.pio/build/clock/firmware.bin',
                '0x0A0000', blank,
                '0x140000', menu,
                '0x160000', wad,
                '0x3FA000', state], check=True)
