# Status and screenshot of a clock running the cyberpunk face, over Wi-Fi.
# Usage: python tools/clockshot.py CLOCK_IP [shot.png]       (the screenshot needs pillow)
import socket, sys, time
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); addr = (sys.argv[1], 41794)
s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1 << 20); s.settimeout(1.5)
def ask(msg, tries=5):
    for _ in range(tries):
        s.sendto(msg, addr)
        try: return s.recv(2000)
        except (socket.timeout, ConnectionResetError): pass
    sys.exit('the clock did not answer')
print(ask(b'DOOMCLOCK?S').decode())
if len(sys.argv) > 2:
    from PIL import Image
    rows = {}; first = ask(b'DOOMCLOCK?P')
    for _ in range(4):
        try:
            while True:
                if len(first) == 482: rows.setdefault(first[0], first[2:])
                if len(rows) == 240: break
                first = s.recv(2000)
        except socket.timeout: pass
        if len(rows) == 240: break
        first = ask(b'DOOMCLOCK?P')                            # lost packets: fill the gaps from another frame
    im = Image.new('RGB', (240, 240))
    for y, d in rows.items():
        for x in range(240):
            v = d[2 * x] << 8 | d[2 * x + 1]; im.putpixel((x, y), ((v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31))
    im.save(sys.argv[2]); print(len(rows), 'lines ->', sys.argv[2])
