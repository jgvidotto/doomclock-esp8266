# Walks a clock running the "show" build through made-up weathers and hours, measuring each scene.
# Usage: python tools/weatherdemo.py CLOCK_IP [seconds per scene] [folder for screenshots]
# The clock goes back to the real weather by itself, even if this script is interrupted.
import os, re, socket, subprocess, sys, time
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.settimeout(1.5); addr = (sys.argv[1], 41794)
secs = float(sys.argv[2]) if len(sys.argv) > 2 else 8; shots = sys.argv[3] if len(sys.argv) > 3 else None
def ask(msg):
    for _ in range(6):
        s.sendto(msg.encode(), addr)
        try: return s.recv(2000).decode('latin1')
        except (socket.timeout, ConnectionResetError): pass
    sys.exit('the clock did not answer')
STEPS = [('clear noon', 13, 10, 0, 33), ('sunset', 18, 5, 1, 28), ('clear night', 23, 10, 0, 19), ('overcast', 10, 20, 3, 22),
         ('rain', 16, 0, 63, 17), ('storm', 21, 30, 95, 20), ('fog', 7, 0, 45, 11), ('snow', 12, 0, 73, -3)]
try:
    for name, h, m, code, temp in STEPS:
        res = []
        for scene in (1, 2, 0):
            if ask(f'DOOMCLOCK?D {h} {m} {code} {temp} {scene} {int(secs) + 20}') != 'ok': sys.exit('this firmware has no demo mode')
            time.sleep(max(secs, 5)); st = ask('DOOMCLOCK?S')
            f, w = (re.search(k + r'=(\d+)/(\d+)/(\d+)', st) for k in (r'fps\*10', 'ms')); res.append(f'{("cyber", "desert", "ranger")[scene]} {int(f[scene + 1]) / 10:4.1f} fps, worst {w[scene + 1]} ms')
            if shots: subprocess.run([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'clockshot.py'), sys.argv[1], f'{shots}/demo_{code}_{h}_{scene}.png'], stdout=subprocess.DEVNULL)
        print(time.strftime('%H:%M:%S'), f'{name:12}', ' | '.join(res), '|', re.search(r'heap=\d+', st)[0], re.search(r'up=\d+s', st)[0], flush=True)
finally: print('back to the real weather:', ask('DOOMCLOCK?D 0 0 0 0 0 0'))
