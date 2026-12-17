"""Toca GATITO (la primera canción de fábrica) con la banda en pantalla y una mano encima, unos 55 s.
  python3 -I simulador/tocar.py                                              escribe app/pruebas/gatito.txt, para el simulador
  base/fm1-base/.venv/bin/python simulador/tocar.py --aparato [--en-banda]   la toca en el FM-1 por USB, como si fueran dedos
--en-banda: la banda ya estaba en la pantalla (si no, la pone). No toca SAVE dos veces: no guarda nada."""
import os, pathlib, sys, time
RAIZ = pathlib.Path(__file__).resolve().parent.parent
BPM = 118; PASO = 15000 / BPM; COMPAS = PASO * 16
BLANCAS = [k for k in range(27) if (53 + k) % 12 in (0, 2, 4, 5, 7, 9, 11)]
ev = []                                   # (ms desde PLAY, orden, argumentos)
def en(t, *o): ev.append((t, o))
def toca(compas, paso, nota, pasos):
    t = (compas * 16 + paso) * PASO + 3
    en(t, 'key', nota - 53, 1); en(t + pasos * PASO, 'key', nota - 53, 0)
def gira(e, n, compas, dura):
    for i in range(abs(n)): en((compas + dura * i / abs(n)) * COMPAS, 'turn', e, 1 if n > 0 else -1)
ARPEGIOS = [(57, 60, 64, 69, 72, 69, 64, 60), (57, 60, 65, 69, 72, 69, 65, 60), (55, 60, 64, 67, 72, 67, 64, 60), (55, 59, 62, 67, 71, 67, 62, 59)]
en(0, 'tap', 'PLAY')                      # 0 a 7: entran de a uno; en el 4, la melodía
gira('K1', -14, 8, .1)                    # 8 a 11: arpegio a mano mientras se abre el filtro
for c in range(4):
    for i, n in enumerate(ARPEGIOS[c]): toca(8 + c, i * 2, n, 1.5)
gira('K1', 16, 8.4, 3.4)
for c, p, n, d in [(12, 12, 72, 2), (12, 14, 76, 2), (13, 8, 69, 3), (13, 12, 72, 4), (14, 12, 67, 2), (14, 14, 72, 2), (15, 4, 79, 3), (15, 8, 77, 2), (15, 10, 76, 2), (15, 12, 74, 4)]: toca(c, p, n, d * .9)
gira('PRESET', 3, 15.97, .02)             # 16 a 23: campanas
gira('K3', 10, 16, 1)
for c, p, n, d in [(16, 0, 76, 3), (16, 3, 72, 3), (16, 6, 69, 8), (17, 0, 77, 3), (17, 3, 72, 3), (17, 6, 69, 8), (18, 0, 79, 3), (18, 3, 76, 3), (18, 6, 72, 6), (18, 12, 74, 2), (18, 14, 76, 2), (19, 0, 74, 6), (19, 8, 71, 4), (19, 12, 67, 4)]: toca(c, p, n, d * .9)
for c, n in [(20, 64), (21, 65), (22, 67), (23, 62)]: toca(c, 0, n, 12)
F = 24 * COMPAS                           # el final: un acorde solo en la sala
en(F - 20, 'tap', 'PLAY')
for i, n in enumerate((57, 64, 69, 72, 76)): en(F + 10 + i * 45, 'key', n - 53, 1); en(F + 1800, 'key', n - 53, 0)
ev.sort(key=lambda x: x[0])
PREPARAR = ['tap GLO', 'tap SAVE', f'tapkey {BLANCAS[8]}', f'tapkey {BLANCAS[8]}', 'tap HOME']

if '--aparato' not in sys.argv:
    s = ['# Generado por simulador/tocar.py'] + PREPARAR + ['tap HOME', 'turn SELECT -20', 'turn SELECT 6', 'expect pista 6', 'expect banda 1', 'wait 1500', 'video demo.rgb', 'wav demo.wav', 'wait 600']
    ahora = 0.0
    for t, (que, *a) in ev:
        if t > ahora + 1e-6: s.append(f'wait {t - ahora:.3f}'); ahora = t
        s.append({'tap': lambda: f'press {a[0]}\nwait 12\nrelease {a[0]}', 'key': lambda: f'key {a[0]} {"down" if a[1] else "up"}', 'turn': lambda: f'turn {a[0]} {a[1]} 0'}[que]())
        if que == 'tap': ahora += 12
    (RAIZ / 'app/pruebas/gatito.txt').write_text('\n'.join(s + ['wait 5500', 'wavstop', 'expect pico <100', 'expect sonando 0', '']))
    sys.exit()

sys.path.insert(0, str(RAIZ / 'base/fm1-base/tools'))
import fm1_remote
f = fm1_remote.FM1(); ENC, LC = fm1_remote.ENC, fm1_remote.LC
for o in PREPARAR + ([] if '--en-banda' in sys.argv else ['tap HOME']) + ['turn SELECT -20', 'turn SELECT 6']: f.run(o.split()); time.sleep(.12)
print('Empieza en 5 segundos…', flush=True); time.sleep(5)
t0 = time.perf_counter(); tarde = 0
try:
    for t, (que, *a) in ev:
        falta = t0 + t / 1000 - time.perf_counter()
        if falta > 0: time.sleep(falta)
        else: tarde = max(tarde, -falta)
        if que == 'key': f.keys = f.keys | 1 << a[0] if a[1] else f.keys & ~(1 << a[0]); f.keys_send()
        elif que == 'turn': f.sysex(LC + [3, ENC.index(a[0]), 64 + a[1]])
        else:
            b = 1 << fm1_remote.BTN.index(a[0]); f.btn |= b; f.buttons(); time.sleep(.03); f.btn &= ~b; f.buttons()
finally:
    f.btn = f.keys = 0; f.buttons(); f.keys_send()      # pase lo que pase, no quedan teclas apretadas
print(f'Listo. Mayor atraso: {tarde * 1000:.0f} ms', flush=True)
time.sleep(.2); os._exit(0)                # el puerto MIDI a veces no se cierra y deja el programa colgado
