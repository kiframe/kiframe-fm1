# KIFRAME para el M-VAVE FM-1

El synth de kiframe.xyz reescrito en C para el FM-1. La **versión 2** corre en un FM-1 desde el 17 de
diciembre de 2026.

- `app/motor.c`: el sonido: 10 voces, 16 sonidos, 6 pistas de batería y 3 de notas, 8 patrones, arpegiador y efectos.
- `app/app.c`, `app/dibujo.h`: controles y pantalla de 240x240.
- `app/pruebas/`: guiones. `basica.txt` comprueba todo; `demo.txt` (lo escribe `simulador/demo.py`) toca la canción.
- `simulador/`: simulador propio, solo necesita el clang de la Mac.
- `base/fm1-base`: la plataforma (MPL-2.0, con felucca-bsp adentro), como submódulo.

## Probarlo

    zsh simulador/compilar.sh app/pruebas/basica.txt
    python3 -I simulador/demo.py && zsh simulador/compilar.sh app/pruebas/demo.txt     # salida/demo.wav y capturas

## Controles

**Siempre:** SELECT elige la pista (6 de batería y 3 de notas), PRESET su sonido o su kit, ALGORITHM el BPM, K1 a K4 lo que
dice abajo la pantalla. PLAY arranca y para; REC graba lo que tocás (con PLAY andando). OCT- y OCT+, la octava.

| Botón | Página | K1 K2 K3 K4 | Teclas |
| --- | --- | --- | --- |
| HOME | Tocar | Filtro, resonancia, eco, sala (batería: tono, largo, sala, volumen) | Notas, o la batería |
| HOME otra vez | La banda del synth web: cada pista es un animalito que salta cuando suena | Igual que HOME | Igual que HOME |
| HOME una tercera vez | Visuales en toda la pantalla: cada pista dibuja lo suyo | Igual que HOME | Igual que HOME |
| SEQ | Los 16 pasos | Igual que HOME | Blancas: pasos. Negras 1 a 9: pista |
| EDIT | Un paso | Fuerza, repeticiones, probabilidad, nota | Blancas: qué paso. Negras: pista |
| ENV | Envolvente | Ataque, caída, sostén, final | Notas |
| ENV otra vez | | Cuánto abre el filtro cada nota, glide, grosor, largo del paso | Notas |
| LFO | Movimiento | Velocidad, cantidad, destino (filtro, tono, volumen, paneo), forma | Notas |
| ARP | Arpegiador | Dirección, velocidad, octavas, acorde (KEY: el que toca en la escala) | Notas |
| ARP otra vez | | HOLD, largo, escala, tónica | Notas |
| FX | Efectos | Drive, crush, chorus, pump | Notas |
| FX otra vez | | Tiempo del eco, repeticiones, tamaño de la sala, FREEZE | Notas |
| SEL | Mezclador | Volumen, paneo, sala, mudo | Blancas 1 a 9: pista. Negras: silenciar |
| GLO | Patrones | Escala, tónica, swing, estilo (FREE, AMBIENT, ACID, TECHNO, HOUSE: sonidos, BPM y efectos, y RANDOM de ese género) | Blancas 1 a 8: patrón A a H. 9 copiar, 10 pegar, 11 borrar, 12 azar, 13 deshacer. Negras 1 a 8: cadena |
| SAVE | Canciones: SELECT elige, PLAY abre y arranca | Igual que HOME | Blancas 1 a 8: abrir. Negras 1 a 8: guardar ahí. 9 a 16: GATITO, HOUSE, ACID, LOFI, DREAM, RANA, TECHNO, JINGLE. Nueva: SELECT hasta el + y PLAY |
| SAVE otra vez | Guarda donde está SELECT (en una de fábrica o nueva, en el primer lugar libre) | | |

Lo que pisaría algo (guardar sobre otra canción, abrir con cambios sin guardar) avisa AGAIN? y pide el mismo toque otra vez.
Al prender, vuelve la última canción guardada. Se puede cambiar de canción sin parar la música.

GLO muestra también cuánto procesador usa (en el simulador, siempre 0). Por MIDI, el canal 10 toca la batería y los demás,
la pista de notas elegida.

Sonidos: LEAD BASS PAD PLUCK ACID SUPER BELL ORGAN STRINGS VOICE KEYS RUBBER GLASS AIR CHIP DEEP.

## Tocarlo solo, por USB

    base/fm1-base/.venv/bin/python simulador/tocar.py --aparato      # GATITO con la banda en pantalla, 57 s

## Compilar el .fwsc

Una sola vez: Podman (`brew install podman`, `podman machine init`) y `sh base/fm1-base/tools/setup_toolchain.sh --only
jieli,ac79-sdk`. Después, con `podman machine start` hecho:

    ./build.sh      # app/build/kiframe.fwsc

Las tipografías necesitan FriBidi (`brew install fribidi`, o una copia de `libfribidi` en `DYLD_FALLBACK_LIBRARY_PATH`).

## Publicar

`git tag v2.0 && git push origin v2.0`: GitHub compila, prueba, firma y publica esa versión (`release.yml`), y después arma
la web con el instalador, el manual y el synth en el navegador (`site.yml`). La tarjeta de The Firmware Hub sale de
`fmhub.json` y `docs/card.png`: se cambian ahí y se suben.
