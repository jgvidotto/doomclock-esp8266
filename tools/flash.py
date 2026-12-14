# Flashes everything to the clock: firmware, blank cache area, reduced WAD and menu graphics.
# Usage (inside firmware/, after "pio run", mkwad.py and mkmenu.py):
#   python ../tools/flash.py COM7 wad_clock.bin menu_graphics.bin
# The clock must be in flashing mode (GPIO0 to GND at power-on). Requires: pip install esptool
import subprocess, sys

port, wad, menu = sys.argv[1], sys.argv[2], sys.argv[3]
cache = 'cache_blank.bin'
open(cache, 'wb').write(b'\xff' * 0x60000)        # 0xA0000..0xFFFFF: engine data cache, starts erased

subprocess.run([sys.executable, '-m', 'esptool', '--port', port, '--baud', '460800', 'write-flash',
                '--flash-mode', 'qio', '--flash-freq', '80m',
                '0x000000', '.pio/build/clock/firmware.bin',
                '0x0A0000', cache,
                '0x100000', wad,
                '0x3A0000', menu], check=True)
