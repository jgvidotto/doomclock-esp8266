# Play Doom on the clock with the PC keyboard, over the serial cable (COM7).
# Keep this window focused and play. Sends the key state ~30 times per second.
import sys, threading, tkinter as tk
import serial

PORT = sys.argv[1] if len(sys.argv) > 1 else 'COM7'

# bits = engine KEYD_* (include/doomdef.h)
ALT, FIRE, USE, CHGW, CHGWDOWN, UP, DOWN, LEFT, RIGHT, SL, SR, MENU, MAP, SPEED = range(1, 15)
KEYS = {
    'Up': UP, 'Down': DOWN, 'Left': LEFT, 'Right': RIGHT,
    'w': UP, 's': DOWN, 'a': SL, 'd': SR,
    'Control_L': FIRE, 'Control_R': FIRE, 'Return': FIRE,
    'space': USE, 'Shift_L': SPEED, 'Shift_R': SPEED,
    'Alt_L': ALT, 'Alt_R': ALT,
    'e': CHGW, 'q': CHGWDOWN,
    'Escape': MENU, 'Tab': MAP, 'm': MAP,
}
HELP = ('Arrows / W S: move and turn    A D: strafe\n'
        'Ctrl or Enter: fire (and select in menus)    Space: open doors\n'
        'Shift: run    E / Q: change weapon    Esc: menu    Tab: map\n'
        'F1: show/hide time and weather on the clock screen')

try:
    ser = serial.Serial(PORT, 115200, timeout=0.1)
except Exception as e:   # no console (shortcut uses pythonw): show the error in a window
    from tkinter import messagebox
    r = tk.Tk(); r.withdraw()
    messagebox.showerror('Doom on the clock', f'Could not open port {PORT}.\n\n'
                         'Check that the USB-serial adapter is plugged into the PC and that no other program '
                         f'is using the port.\n\nDetails: {e}')
    sys.exit(1)
pressed = set()
hide_info = False

root = tk.Tk()
root.title('Doom on the clock - controller')
tk.Label(root, text=HELP, justify='left', font=('Consolas', 11)).pack(padx=10, pady=6)
status = tk.Label(root, text='keys: -', font=('Consolas', 11), fg='#a00')
status.pack()
log = tk.Text(root, height=10, width=100, font=('Consolas', 9))
log.pack(padx=10, pady=6)

def key_mask():
    m = 0
    for k in pressed:
        b = KEYS.get(k)
        if b: m |= 1 << b
    return m

def send():
    m = key_mask()
    # 3-byte packet: 0x80|bits 0-6, bits 7-13, bits 14-15 + bit 2 = hide time and weather
    ser.write(bytes([0x80 | (m & 0x7F), (m >> 7) & 0x7F, ((m >> 14) & 3) | (4 if hide_info else 0)]))
    status.config(text='keys: ' + (' '.join(sorted(pressed)) or '-') +
                  '    time and weather: ' + ('hidden' if hide_info else 'shown'))
    root.after(30, send)

def key_down(e):
    global hide_info
    k = e.keysym if len(e.keysym) > 1 else e.keysym.lower()
    if k == 'F1':
        if 'F1' not in pressed: hide_info = not hide_info   # ignore auto-repeat while held
        pressed.add('F1'); return 'break'
    pressed.add(k)
    return 'break'          # keep Alt/Tab from acting on the window

def key_up(e):
    k = e.keysym if len(e.keysym) > 1 else e.keysym.lower()
    pressed.discard(k)
    return 'break'

def focus_lost(e):
    pressed.clear()

lines = []
def read_serial():
    buf = b''
    while True:
        d = ser.read(256)
        if not d: continue
        buf += d
        while b'\n' in buf:
            l, buf = buf.split(b'\n', 1)
            t = l.decode('latin1', 'replace').strip()
            if t: lines.append(t)

def show_log():
    while lines:
        log.insert('end', lines.pop(0) + '\n'); log.see('end')
    root.after(200, show_log)

root.bind('<KeyPress>', key_down)
root.bind('<KeyRelease>', key_up)
root.bind('<FocusOut>', focus_lost)
threading.Thread(target=read_serial, daemon=True).start()
send(); show_log()
root.mainloop()
ser.write(bytes([0x80, 0, 0]))
