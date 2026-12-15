#!/usr/bin/env python3
"""Sends a new firmware, WAD and/or menu graphics to the clock over Wi-Fi (firmware/src/ota.cpp).

Usage, inside firmware/ (after "pio run", mkwad.py and mkmenu.py as needed):
  python ../tools/ota.py --firmware .pio/build/clock/firmware.bin
  python ../tools/ota.py --wad wad_clock.bin --menu menu_graphics.bin
  python ../tools/ota.py --all          (firmware + wad_clock.bin + menu_graphics.bin)

The clock looks for this tool only when it goes online: at power-on and every 30 minutes.
Leave it running and unplug/replug the clock to start right away.
If the broadcast doesn't reach the clock (several network adapters, VPN), pass --host <clock IP>.
Only the PC makes outgoing connections, so Windows Firewall doesn't need a new rule.
"""
import argparse, gzip, hashlib, socket, struct, sys, time

PORT = 41794
LAYOUT = 1                      # must match LAYOUT_VERSION in firmware/include/flash_layout.h
FW_MAX = 0x0A0000
STAGE_SIZE = 0x140000 - 0x0A0000
MENU_ADDR, WAD_ADDR, STATE_ADDR = 0x140000, 0x160000, 0x3FA000
PART_DATA, PART_FIRMWARE, PART_DONE = 1, 2, 3


def firmware_payload(path, force):
    b = open(path, 'rb').read()
    if b[0] != 0xE9:
        sys.exit(f'{path}: not an ESP8266 firmware image')
    if len(b) > FW_MAX:
        sys.exit(f'{path}: {len(b)} bytes, more than the {FW_MAX // 1024} KB firmware area')
    # flash mode / size / speed in the header: QIO, 4 MB, 80 MHz (what the clock was flashed with)
    if (b[2], b[3]) != (0x00, 0x4F) and not force:
        sys.exit(f'{path}: header says flash mode {b[2]:#x}, size/speed {b[3]:#x}; expected 0x0 / 0x4f (QIO, 4 MB, 80 MHz). '
                 'Use --force if you mean it.')
    gz = gzip.compress(b, 9, mtime=0)
    if len(gz) > STAGE_SIZE:
        sys.exit(f'{path}: compressed firmware ({len(gz)} bytes) does not fit the staging area')
    print(f'firmware: {len(b)} bytes, {len(gz)} compressed')
    return gz


def data_payload(path, addr, limit, what):
    b = open(path, 'rb').read()
    if len(b) > limit - addr:
        sys.exit(f'{path}: {len(b)} bytes, the {what} area has {limit - addr}')
    print(f'{what}: {len(b)} bytes at {addr:#08x}')
    return b


def local_ips():
    ips = set()
    try:
        for info in socket.getaddrinfo(socket.gethostname(), None, socket.AF_INET):
            ips.add(info[4][0])
    except OSError:
        pass
    try:                                    # address of the default route
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.connect(('10.255.255.255', 1))
        ips.add(s.getsockname()[0]); s.close()
    except OSError:
        pass
    ips.discard('127.0.0.1')
    return sorted(ips) or ['0.0.0.0']


def find_clock(host, wait):
    """Says hello every 0.1 s (broadcast on every adapter, or straight to --host) until the clock answers."""
    socks = []
    for ip in ([None] if host else local_ips()):
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
        s.bind((ip or '0.0.0.0', 0)); s.settimeout(0.0)
        socks.append(s)
    dest = (host or '255.255.255.255', PORT)
    print('waiting for the clock (it checks at power-on and every 30 min; unplug/replug it to start now)...')
    t0 = last = time.time()
    while wait == 0 or time.time() - t0 < wait:
        for s in socks:
            try: s.sendto(b'DOOMCLOCK?1', dest)
            except OSError: pass
        end = time.time() + 0.1
        while time.time() < end:
            for s in socks:
                try:
                    data, addr = s.recvfrom(64)
                except (BlockingIOError, OSError):
                    continue
                if data.startswith(b'DOOMCLOCK!1'):
                    for x in socks: x.close()
                    return addr[0], data.decode(errors='replace').strip()
            time.sleep(0.005)
        if time.time() - last > 60:
            last = time.time(); print(f'  still waiting ({int(last - t0) // 60} min)')
    sys.exit('the clock did not show up')


class Link:
    def __init__(self, ip):
        self.s = socket.create_connection((ip, PORT), timeout=10)
        self.s.settimeout(60)
        self.buf = b''

    def line(self):
        while b'\n' not in self.buf:
            d = self.s.recv(256)
            if not d: raise ConnectionError('the clock closed the connection')
            self.buf += d
        l, self.buf = self.buf.split(b'\n', 1)
        return l.decode(errors='replace').strip()

    def part(self, kind, addr, data, label):
        md5 = hashlib.md5(data).digest() if data else b'\0' * 16
        self.s.sendall(struct.pack('<4sIII16s', b'DCUP', kind, addr, len(data), md5))
        r = self.line()
        if kind == PART_DONE:
            return r
        if r != 'GO':
            raise RuntimeError(f'{label}: {r}')
        t0, step = time.time(), 16384
        for i in range(0, len(data), step):
            self.s.sendall(data[i:i + step])
            pct = min(100, (i + step) * 100 // len(data))
            print(f'\r  {label}: {pct:3d}%  ({(i + step) / 1024 / max(time.time() - t0, 0.01):.0f} KB/s)', end='', flush=True)
        print('\r  ' + label + ': sent, the clock is checking it...' + ' ' * 20, end='', flush=True)
        r = self.line()
        if r != 'OK':
            print(); raise RuntimeError(f'{label}: {r}')
        print(f'\r  {label}: ok ({time.time() - t0:.0f} s)' + ' ' * 30)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--firmware'); ap.add_argument('--wad'); ap.add_argument('--menu')
    ap.add_argument('--all', action='store_true', help='firmware.bin, wad_clock.bin and menu_graphics.bin with their default paths')
    ap.add_argument('--host', help='clock IP, if the broadcast does not reach it')
    ap.add_argument('--wait', type=float, default=0, help='give up after this many seconds (default: wait forever)')
    ap.add_argument('--force', action='store_true', help='accept a firmware header with other flash settings')
    a = ap.parse_args()
    if a.all:
        a.firmware = a.firmware or '.pio/build/clock/firmware.bin'
        a.wad = a.wad or 'wad_clock.bin'
        a.menu = a.menu or 'menu_graphics.bin'
    if not (a.firmware or a.wad or a.menu):
        ap.error('nothing to send: give --firmware, --wad, --menu or --all')

    # read and check everything before touching the clock
    parts = []
    if a.menu: parts.append((PART_DATA, MENU_ADDR, data_payload(a.menu, MENU_ADDR, WAD_ADDR, 'menu graphics'), 'menu'))
    if a.wad: parts.append((PART_DATA, WAD_ADDR, data_payload(a.wad, WAD_ADDR, STATE_ADDR, 'WAD'), 'WAD'))
    if a.firmware: parts.append((PART_FIRMWARE, 0, firmware_payload(a.firmware, a.force), 'firmware'))

    ip, hello = find_clock(a.host, a.wait)
    print(f'clock found at {ip} ({hello})')
    link = Link(ip)
    info = link.line()
    print(f'  {info}')
    if f'layout={LAYOUT}' not in info.split():
        sys.exit('the clock uses another flash layout; flash it once over serial with tools/flash.py')
    try:
        for kind, addr, data, label in parts:
            link.part(kind, addr, data, label)
        print('  ' + link.part(PART_DONE, 0, b'', 'done'))
    except (OSError, RuntimeError, ConnectionError) as e:
        print(f'\nfailed: {e}')
        print('The old firmware is still in place (it only changes after "done" is acknowledged).')
        print('If a WAD or menu write was cut, the clock stays online waiting instead of starting Doom:')
        print('run this tool again with the same files to finish.')
        sys.exit(1)
    print('Done. The clock is restarting' + (' into the new firmware (it unpacks for a few seconds: keep it powered).' if a.firmware else '.'))


if __name__ == '__main__':
    main()
