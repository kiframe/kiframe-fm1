"""Escribe app/pruebas/demo.txt: una canción corta tocada con los controles del FM-1 (unos 50 s), página por página."""
import pathlib
BPM = 112; PASO = 15000 / BPM; COMPAS = PASO * 16
NEGRAS = {1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25}     # teclas negras, contando desde el fa de la izquierda
ev = []                                   # (ms, orden)
def en(t, s): ev.append((t, s))
def tecla(nota, t, dura): en(t, f'key {nota - 53} down'); en(t + dura, f'key {nota - 53} up')
def blanca(n, t): en(t, f'key w{n} down'); en(t + 60, f'key w{n} up')
def boton(b, t): en(t, f'press {b}'); en(t + 30, f'release {b}')
def girar(e, n, t, dura):
    for i in range(abs(n)): en(t + dura * i / abs(n), f'turn {e} {1 if n > 0 else -1} 0')
def foto(n, t): en(t, f'shot demo-{n}.ppm')
C = lambda n: I + COMPAS * n
en(0, 'video demo.rgb'); en(0, 'wav demo.wav'); foto(1, 900)
I = 1300; boton('PLAY', I)                # 0-2: patrón A, bajo y batería; se abre el filtro del bajo
girar('SELECT', 1, C(0) + 300, 10); girar('K1', -10, C(0) + 350, 200); girar('K1', 16, C(.5), COMPAS * .95)
boton('GLO', C(1.5)); blanca(1, C(1.6)); foto(2, C(1.8))      # patrón B desde el compás 2: palmas y acordes
boton('HOME', C(2.1)); girar('SELECT', -1, C(2.1) + 80, 10)
girar('PRESET', 0, C(2.2), 10); girar('K3', 10, C(2.3), 200)
mel = [(0, 72, 3), (3, 75, 3), (6, 79, 4), (11, 77, 2), (14, 75, 2), (16, 74, 3), (19, 70, 3), (22, 72, 8),
       (32, 72, 3), (35, 75, 3), (38, 79, 3), (42, 77, 2), (44, 75, 2), (46, 74, 2), (48, 70, 4), (52, 67, 3), (56, 72, 7)]
for p, n, d in mel: tecla(n, C(3) + p * PASO + 3, d * PASO * .9)      # 3-7: melodía con LEAD
foto(3, C(4.5)); boton('LFO', C(5.6)); girar('K2', 22, C(5.65), COMPAS * .5); foto(4, C(6.4)); girar('K2', -22, C(6.7), COMPAS * .2)
boton('HOME', C(6.93)); girar('PRESET', 12, C(6.94), 60)              # GLASS con arpegiador y acordes
boton('ARP', C(7) - 60); girar('K1', 3, C(7) - 50, 10); girar('K3', 1, C(7) - 40, 10)
for k, ac in enumerate([(60, 63, 67), (56, 60, 63), (58, 62, 65), (55, 58, 62)]):
    for n in ac: tecla(n, C(7 + k) + 4, COMPAS * .97)
foto(5, C(8.3)); boton('FX', C(8.6)); girar('K3', 25, C(8.7), COMPAS * .5); girar('K4', 25, C(9.3), COMPAS * .5); foto(6, C(9.95))
boton('ARP', C(10.8)); girar('K1', -3, C(10.97), 20)
boton('HOME', C(11) - 40); girar('SELECT', 1, C(11) - 30, 10); girar('PRESET', 3, C(11) - 20, 15)     # el bajo pasa a ACID
boton('ENV', C(11.1)); boton('ENV', C(11.2)); girar('K1', 18, C(11.4), COMPAS); foto(7, C(12.4))
boton('FX', C(12.5)); girar('K1', 24, C(12.6), COMPAS * .8); foto(8, C(13.5))
boton('SEL', C(13.6)); foto(9, C(14.2))
boton('GLO', C(14.3)); blanca(3, C(14.5))                             # 15: patrón D, el remate
boton('SEQ', C(15.05)); girar('SELECT', -6, C(15.1), 200); foto(10, C(15.6))
boton('HOME', C(15.8)); girar('SELECT', 5, C(15.82), 60); girar('PRESET', -6, C(15.9), 40)
F = C(16); boton('PLAY', F - 25)                                      # el final: una campana sola en la sala
for n in (60, 67, 72, 75): tecla(n, F + 20 + (n - 60) * 14, 900)
foto(11, F + 500); boton('SAVE', F + 1400); boton('SAVE', F + 1500); foto(12, F + 1700); en(F + 7000, 'wavstop')
out, ahora = ['# Generado por simulador/demo.py'], 0.0
for t, s in sorted(ev, key=lambda x: x[0]):
    if t > ahora + 1e-6: out.append(f'wait {t - ahora:.3f}'); ahora = t
    out.append(s)
pathlib.Path(__file__).parent.parent.joinpath('app/pruebas/demo.txt').write_text('\n'.join(out + ['expect pico <100', 'expect sonando 0', 'expect sucio 0', '']))
