# Gera as figuras do menu do Doom na resolucao da tela do relogio.
#   menu_figuras.bin               -> gravar na flash em MENU_PHYS (RGB565, bytes ja na ordem do SPI, 0x0000 = transparente)
#   lib/doom/src/menu_figuras.h     -> tabela de figuras (largura, altura, posicao na flash)
#   previa_menu.png (argumento)     -> previa das 4 telas
# Figuras em tamanho original (1 pixel do Doom = 1 pixel da tela). Grupos largos demais sao reduzidos
# por igual, com suavizacao, so o necessario para caber em 240 px.
import struct, sys
from PIL import Image

# uso: python tools/mkmenu.py doom1.wad MG21DOOM/mg21wadutil/gbadoom.wad previa.png   (rodar dentro de firmware/)
PASTA_WAD = sys.argv[1]
WAD_EXTRA = sys.argv[2]          # M_ARUN e M_GAMMA (so existem no GBA Doom)
MENU_PHYS = 0x3A0000

def ler_wad(f):
    w = open(f, 'rb').read(); n, off = struct.unpack_from('<4xii', w); d = {}
    for i in range(n):
        p, s, nm = struct.unpack_from('<ii8s', w, off + 16 * i)
        d[nm.rstrip(b'\0').decode('latin1')] = w[p:p + s]
    return d
L = ler_wad(WAD_EXTRA); L.update(ler_wad(PASTA_WAD))
PAL = L['PLAYPAL'][:768]

def figura(nome):
    d = L[nome]; w, h, lo, to = struct.unpack_from('<hhhh', d)
    im = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    for x in range(w):
        (co,) = struct.unpack_from('<I', d, 8 + 4 * x)
        while d[co] != 255:
            top, ln = d[co], d[co + 1]
            for j in range(ln):
                c = d[co + 3 + j]; im.putpixel((x, top + j), (PAL[3*c], PAL[3*c+1], PAL[3*c+2], 255))
            co += ln + 4
    return im.crop(im.getbbox())          # tira as colunas vazias

# (grupo, figuras, largura maxima). Itens deixam espaco para a caveira (24 px) a esquerda.
GRUPOS = [
    ('logo',   ['M_DOOM'], 236),
    ('main',   ['M_NGAME', 'M_OPTION', 'M_LOADG', 'M_SAVEG'], 208),
    ('epi_t',  ['M_EPISOD'], 236),
    ('epi',    ['M_EPI1', 'M_EPI2', 'M_EPI3'], 208),
    ('skill_t',['M_NEWG', 'M_SKILL'], 236),
    ('skill',  ['M_JKILL', 'M_ROUGH', 'M_HURT', 'M_ULTRA', 'M_NMARE'], 208),
    ('opt_t',  ['M_OPTTTL'], 236),
    ('opt',    ['M_ENDGAM', 'M_MESSG', 'M_ARUN', 'M_GAMMA', 'M_SVOL', 'M_MSGON', 'M_MSGOFF'], 0),
    ('skull',  ['M_SKULL1', 'M_SKULL2'], 0),
]

def reduz(im, esc):
    if esc >= 1: return im
    w, h = max(1, round(im.width * esc)), max(1, round(im.height * esc))
    # reducao com alfa pre-multiplicado, para a borda nao escurecer
    pm = Image.new('RGBA', im.size); pm.paste(im, (0, 0))
    return im.resize((w, h), Image.LANCZOS)

figs = {}
for grupo, nomes, maxw in GRUPOS:
    ims = {n: figura(n) for n in nomes}
    if grupo == 'opt':   # rotulo + valor (Messages: ON) tem que caber junto
        larg = max(ims[n].width for n in ['M_ENDGAM', 'M_MESSG', 'M_ARUN', 'M_GAMMA', 'M_SVOL'])
        larg = max(larg, ims['M_ARUN'].width + 8 + ims['M_MSGOFF'].width, ims['M_MESSG'].width + 8 + ims['M_MSGOFF'].width,
                   ims['M_GAMMA'].width + 8 + 30)
        esc = min(1.0, 208 / larg)
    elif maxw: esc = min(1.0, maxw / max(i.width for i in ims.values()))
    else: esc = 1.0
    for n, im in ims.items(): figs[n] = reduz(im, esc)
    print(f'{grupo:8s} escala {esc:.2f}  ' + ' '.join(f'{n}={figs[n].width}x{figs[n].height}' for n in nomes))

def rgb565(r, g, b):
    c = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
    return c or 0x0020                     # 0x0000 fica reservado para "transparente"

blob = bytearray(); tabela = []
for n, im in figs.items():
    w = im.width + (im.width & 1)          # linha com numero par de pixels (leitura da flash em blocos de 4 bytes)
    tabela.append((n, im.width, im.height, len(blob)))
    for y in range(im.height):
        for x in range(w):
            if x < im.width:
                r, g, b, a = im.getpixel((x, y))
                c = rgb565(r, g, b) if a >= 128 else 0
            else: c = 0
            blob += struct.pack('>H', c)   # big-endian = ordem de bytes que vai direto para o SPI
open('menu_figuras.bin', 'wb').write(blob)

h = ['// Gerado por mkmenu.py: figuras do menu do Doom na resolucao da tela, gravadas na flash em MENU_PHYS.',
     '#pragma once', '#include <stdint.h>', '#define MENU_PHYS 0x%06Xu' % MENU_PHYS, 'enum {']
h += ['  MI_%s,' % n[2:] for n, *_ in tabela] + ['  MI_COUNT', '};',
     'typedef struct { uint16_t w, h; uint32_t off; } menu_fig_t;',
     'extern const menu_fig_t menu_figs[MI_COUNT];', 'extern const char menu_fig_names[MI_COUNT][9];', '#ifdef MENU_FIGURAS_IMPL',
     'const char menu_fig_names[MI_COUNT][9] = { ' + ', '.join('"%s"' % n for n, *_ in tabela) + ' };',
     'const menu_fig_t menu_figs[MI_COUNT] = {']
h += ['  { %d, %d, 0x%05X },  // %s' % (w, hh, o, n) for n, w, hh, o in tabela] + ['};', '#endif']
open('lib/doom/src/menu_figuras.h', 'w').write('\n'.join(h) + '\n')
print('total', len(blob), 'bytes; termina em 0x%06X' % (MENU_PHYS + len(blob)))

# previa das telas, com a mesma posicao que o firmware usa
def tela(titulos, itens, ty, iy, sel=0, valores=None):
    bg = Image.new('RGB', (240, 192), (40, 30, 25)); y = ty
    for t in titulos:
        im = figs[t]; bg.paste(im, ((240 - im.width) // 2 & ~1, y), im); y += im.height + 4
    w = max(figs[i].width for i in itens) + (60 if valores else 0)
    x0 = ((240 - w + 24) // 2) & ~1
    for i, n in enumerate(itens):
        bg.paste(figs[n], (x0, iy + i * 18), figs[n])
        if valores and n in valores:
            v = figs[valores[n]]; bg.paste(v, (x0 + figs[n].width + 8, iy + i * 18), v)
    sk = figs['M_SKULL1']; bg.paste(sk, (x0 - 24, iy + sel * 18 - 2), sk)
    return bg
telas = [tela(['M_DOOM'], ['M_NGAME', 'M_OPTION', 'M_LOADG', 'M_SAVEG'], 4, 76),
         tela(['M_EPISOD'], ['M_EPI1', 'M_EPI2', 'M_EPI3'], 20, 56),
         tela(['M_NEWG', 'M_SKILL'], ['M_JKILL', 'M_ROUGH', 'M_HURT', 'M_ULTRA', 'M_NMARE'], 6, 60, 2),
         tela(['M_OPTTTL'], ['M_ENDGAM', 'M_MESSG', 'M_ARUN', 'M_GAMMA', 'M_SVOL'], 10, 56, 1, {'M_MESSG': 'M_MSGON', 'M_ARUN': 'M_MSGOFF'})]
out = Image.new('RGB', (4 * 250, 192), (255, 255, 255))
for i, t in enumerate(telas): out.paste(t, (i * 250, 0))
out.resize((out.width * 2, out.height * 2), Image.NEAREST).save(sys.argv[3])
