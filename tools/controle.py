# Controle do Doom no relogio pelo teclado do PC, via cabo serial (COM7).
# Deixe esta janela em foco e jogue. Manda o estado das teclas ~30 vezes por segundo.
import sys, threading, tkinter as tk
import serial

PORTA = sys.argv[1] if len(sys.argv) > 1 else 'COM7'

# bits = KEYD_* do motor (include/doomdef.h)
ALT, FIRE, USE, CHGW, CHGWDOWN, UP, DOWN, LEFT, RIGHT, SL, SR, MENU, MAP, SPEED = range(1, 15)
TECLAS = {
    'Up': UP, 'Down': DOWN, 'Left': LEFT, 'Right': RIGHT,
    'w': UP, 's': DOWN, 'a': SL, 'd': SR,
    'Control_L': FIRE, 'Control_R': FIRE, 'Return': FIRE,
    'space': USE, 'Shift_L': SPEED, 'Shift_R': SPEED,
    'Alt_L': ALT, 'Alt_R': ALT,
    'e': CHGW, 'q': CHGWDOWN,
    'Escape': MENU, 'Tab': MAP, 'm': MAP,
}
AJUDA = ('Setas / W S: andar e virar    A D: andar de lado\n'
         'Ctrl ou Enter: atirar (e escolher no menu)    Espaco: abrir porta\n'
         'Shift: correr    E / Q: trocar arma    Esc: menu    Tab: mapa\n'
         'F1: mostrar/esconder hora e clima na tela do relogio')

try:
    ser = serial.Serial(PORTA, 115200, timeout=0.1)
except Exception as e:   # sem console (atalho usa pythonw): mostra o erro numa janela
    from tkinter import messagebox
    r = tk.Tk(); r.withdraw()
    messagebox.showerror('Doom no relogio', f'Nao consegui abrir a porta {PORTA}.\n\n'
                         'Confira se o adaptador USB-serial esta ligado ao PC e se nenhum outro programa '
                         f'esta usando a porta.\n\nDetalhe: {e}')
    sys.exit(1)
apertadas = set()
esconder_info = False

root = tk.Tk()
root.title('Doom no relogio - controle')
tk.Label(root, text=AJUDA, justify='left', font=('Consolas', 11)).pack(padx=10, pady=6)
estado = tk.Label(root, text='teclas: -', font=('Consolas', 11), fg='#a00')
estado.pack()
log = tk.Text(root, height=10, width=100, font=('Consolas', 9))
log.pack(padx=10, pady=6)

def mascara():
    m = 0
    for k in apertadas:
        b = TECLAS.get(k)
        if b: m |= 1 << b
    return m

def envia():
    m = mascara()
    # pacote de 3 bytes: 0x80|bits 0-6, bits 7-13, bits 14-15 + bit 2 = esconder hora e clima
    ser.write(bytes([0x80 | (m & 0x7F), (m >> 7) & 0x7F, ((m >> 14) & 3) | (4 if esconder_info else 0)]))
    estado.config(text='teclas: ' + (' '.join(sorted(apertadas)) or '-') +
                  '    hora e clima: ' + ('escondidos' if esconder_info else 'na tela'))
    root.after(30, envia)

def aperta(e):
    global esconder_info
    k = e.keysym if len(e.keysym) > 1 else e.keysym.lower()
    if k == 'F1':
        if 'F1' not in apertadas: esconder_info = not esconder_info   # ignora a repeticao da tecla segurada
        apertadas.add('F1'); return 'break'
    apertadas.add(k)
    return 'break'          # nao deixa Alt/Tab mexer na janela

def solta(e):
    k = e.keysym if len(e.keysym) > 1 else e.keysym.lower()
    apertadas.discard(k)
    return 'break'

def perdeu_foco(e):
    apertadas.clear()

linhas = []
def le_serial():
    buf = b''
    while True:
        d = ser.read(256)
        if not d: continue
        buf += d
        while b'\n' in buf:
            l, buf = buf.split(b'\n', 1)
            t = l.decode('latin1', 'replace').strip()
            if t: linhas.append(t)

def mostra_log():
    while linhas:
        log.insert('end', linhas.pop(0) + '\n'); log.see('end')
    root.after(200, mostra_log)

root.bind('<KeyPress>', aperta)
root.bind('<KeyRelease>', solta)
root.bind('<FocusOut>', perdeu_foco)
threading.Thread(target=le_serial, daemon=True).start()
envia(); mostra_log()
root.mainloop()
ser.write(bytes([0x80, 0, 0]))
