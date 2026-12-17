"""Escribe app/pruebas/demo.txt: una canción corta tocada con los controles del FM-1 (unos 34 s)."""
import pathlib
BPM = 112; PASO = 15000 / BPM; COMPAS = PASO * 16
ev = []                                   # (ms, orden)
def en(t, s): ev.append((t, s))
def tecla(nota, t, dura): en(t, f'key {nota - 53} down'); en(t + dura, f'key {nota - 53} up')
def boton(b, t): en(t, f'press {b}'); en(t + 30, f'release {b}')
def girar(e, n, t, dura):
    for i in range(abs(n)): en(t + dura * i / abs(n), f'turn {e} {1 if n > 0 else -1} 0')
en(0, 'video demo.rgb'); en(0, 'wav demo.wav'); en(700, 'shot 1-dormido.ppm')
boton('SEQ', 800); girar('K1', -14, 850, 150); en(1100, 'shot 2-secuenciador.ppm')
I = 1300; boton('PLAY', I)                # bajo y batería, el filtro del bajo se abre
girar('K1', 18, I + COMPAS * .6, COMPAS * 1.3)
boton('HOME', I + COMPAS * 2 - 400); girar('PRESET', 2, I + COMPAS * 2 - 330, 60)
t = I + COMPAS * 2                        # acordes con PAD
for k, ac in enumerate([(60, 63, 67), (60, 63, 68), (58, 62, 65), (58, 62, 67)]):
    for n in ac: tecla(n, t + COMPAS * k + 5, COMPAS * .93)
en(t + COMPAS * 1.4, 'shot 3-pad.ppm')
t += COMPAS * 4; girar('PRESET', -2, t - 60, 40)
mel = [(0, 72, 3), (3, 75, 3), (6, 79, 4), (11, 77, 2), (14, 75, 2), (16, 74, 3), (19, 70, 3), (22, 72, 8),
       (32, 72, 3), (35, 75, 3), (38, 79, 3), (42, 77, 2), (44, 75, 2), (46, 74, 2), (48, 70, 4), (52, 67, 3), (56, 72, 7)]
for p, n, d in mel: tecla(n, t + p * PASO + 3, d * PASO * .9)   # melodía con LEAD, cada vez con más eco
girar('K3', 8, t + COMPAS * 1.5, COMPAS); en(t + COMPAS * 2.45, 'shot 4-lead.ppm'); girar('K1', 9, t + COMPAS * 3, COMPAS * .8)
t += COMPAS * 4; girar('PRESET', -1, t - 60, 40); girar('K4', 10, t, COMPAS)
for k, ac in enumerate([(60, 63, 67, 72), (56, 60, 63, 68), (58, 62, 65, 70), (55, 58, 62, 67)]):
    for p in range(0, 16, 2): tecla(ac[[0, 1, 2, 3, 2, 1, 3, 2][p // 2]], t + COMPAS * k + p * PASO + 3, PASO * 1.2)
en(t + COMPAS * 2.3, 'shot 5-pluck.ppm')
F = t + COMPAS * 4; tecla(60, F + 3, 600); boton('PLAY', F + 60); en(F + 3600, 'wavstop')
out, ahora = ['# Generado por simulador/demo.py'], 0.0
for t, s in sorted(ev, key=lambda x: x[0]):
    if t > ahora + 1e-6: out.append(f'wait {t - ahora:.3f}'); ahora = t
    out.append(s)
pathlib.Path(__file__).parent.parent.joinpath('app/pruebas/demo.txt').write_text('\n'.join(out + ['expect pico <100', 'expect sonando 0', '']))
