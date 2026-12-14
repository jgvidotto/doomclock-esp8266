# Shrinks the converted MG21DOOM WAD to fit in the clock's flash.
# Doesn't delete lumps (the engine looks them up by name): just points several at the same data.
import struct, sys
src, dst, keep = sys.argv[1], sys.argv[2], set(sys.argv[3].split(','))   # e.g. E1M1,E1M3,E1M5
b = open(src, 'rb').read()
n, off = struct.unpack_from('<II', b, 4)
L = []
for i in range(n):
    p, s, nm = struct.unpack_from('<II8s', b, off + 16 * i)
    L.append([nm, p, s])
name = lambda e: e[0].rstrip(b'\0').decode('latin1')
idx = {}
for i, e in enumerate(L): idx.setdefault(name(e), i)
MAPLUMPS = ('THINGS','LINEDEFS','SIDEDEFS','VERTEXES','SEGS','SSECTORS','NODES','SECTORS','REJECT','BLOCKMAP')
alias = {}   # index -> index whose data will be used
small_ds = min((i for i, e in enumerate(L) if name(e).startswith('DS')), key=lambda i: L[i][2])
for i, e in enumerate(L):
    nm = name(e)
    if nm.startswith('DS') and i != small_ds: alias[i] = small_ds
    if nm in ('HELP1', 'HELP2', 'CREDIT', 'WIMAP0'): alias[i] = idx['TITLEPIC']
# levels not kept become copies of the first kept one
first = sorted(keep)[0]
for i, e in enumerate(L):
    nm = name(e)
    if nm.startswith('E1M') and nm not in keep:
        for k in range(10): alias[i + 1 + k] = idx[first] + 1 + k
# build: unique data in order, 4-byte aligned
out = bytearray(b'IWAD' + b'\0' * 8)
pos = {}
for i, e in enumerate(L):
    if i in alias or e[2] == 0: continue
    while len(out) % 4: out.append(0)
    pos[i] = len(out); out += b[e[1]:e[1] + e[2]]
while len(out) % 4: out.append(0)
diroff = len(out)
for i, e in enumerate(L):
    j = alias.get(i, i)
    p = pos.get(j, 0) if L[j][2] else 0
    out += struct.pack('<II8s', p, L[j][2] if i in alias else e[2], e[0])
struct.pack_into('<II', out, 4, n, diroff)
blob = struct.pack('<I', len(out)) + out          # the port reads [size][WAD]
open(dst, 'wb').write(blob)
print('lumps', n, 'size', len(blob))
