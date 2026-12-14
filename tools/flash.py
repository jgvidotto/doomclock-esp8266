# Grava tudo no relogio: firmware, area de cache vazia, WAD reduzido e figuras do menu.
# Uso (dentro de firmware/, depois de "pio run", mkwad.py e mkmenu.py):
#   python ../tools/flash.py COM7 wad_relogio.bin menu_figuras.bin
# O relogio tem que estar em modo de gravacao (GPIO0 no GND ao ligar). Precisa de: pip install esptool
import subprocess, sys

porta, wad, menu = sys.argv[1], sys.argv[2], sys.argv[3]
cache = 'cache_vazio.bin'
open(cache, 'wb').write(b'\xff' * 0x60000)        # 0xA0000..0xFFFFF: cache de dados do motor, comeca apagada

subprocess.run([sys.executable, '-m', 'esptool', '--port', porta, '--baud', '460800', 'write-flash',
                '--flash-mode', 'qio', '--flash-freq', '80m',
                '0x000000', '.pio/build/relogio/firmware.bin',
                '0x0A0000', cache,
                '0x100000', wad,
                '0x3A0000', menu], check=True)
