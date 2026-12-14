# Gera src/font10x18.h: fonte 10x18 (Consolas Bold) para as faixas de hora e clima. Indice 95 = simbolo de grau (char 127).
from PIL import Image, ImageDraw, ImageFont
import sys
W, H = 10, 18
# uso: python tools/mkfont.py fonte_mono_bold.ttf previa.png   (rodar dentro de firmware/)
f = ImageFont.truetype(sys.argv[1], 17)
chars = [chr(c) for c in range(32, 127)] + ['\u00b0']
rows = []
for ch in chars:
    im = Image.new('L', (W, H), 0); d = ImageDraw.Draw(im)
    d.text((0, -1), ch, font=f, fill=255)
    for y in range(H):
        rows.append(sum(1 << x for x in range(W) if im.getpixel((x, y)) > 110))
out = ['// Gerado por mkfont.py (Consolas Bold 17 px), 10x18, ASCII 32-126 e grau (char 127).',
       '#pragma once', '#include <pgmspace.h>', '#define FONT_W 10', '#define FONT_H 18',
       'static const uint16_t font10x18[%d] PROGMEM = {' % len(rows)]
for i in range(0, len(rows), H):
    out.append('  ' + ','.join('0x%03x' % r for r in rows[i:i + H]) + ',  // %d' % (32 + i // H))
out.append('};')
open('src/font10x18.h', 'w').write('\n'.join(out) + '\n')
prev = Image.new('L', (W * 32, H * 3), 0)
for i in range(len(chars)):
    for y in range(H):
        for x in range(W):
            if rows[i * H + y] >> x & 1: prev.putpixel(((i % 32) * W + x, (i // 32) * H + y), 255)
prev.resize((W * 32 * 3, H * 3 * 3), Image.NEAREST).save(sys.argv[2])
