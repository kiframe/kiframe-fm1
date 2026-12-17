# Kiframe Synth para el M-VAVE FM-1

El synth de kiframe.xyz reescrito en C para el FM-1. **Prototipo:** corre en un simulador en la Mac y
compila para el aparato, pero todavía no se instaló en ninguno.

- `app/motor.c`: el sonido (8 voces, batería, secuenciador de 16 pasos, filtro y eco).
- `app/app.c`, `app/dibujo.h`: controles y pantalla de 240x240.
- `app/pruebas/`: guiones. `basica.txt` comprueba todo; `demo.txt` (lo escribe `simulador/demo.py`) toca la canción.
- `simulador/`: simulador propio, solo necesita el clang de la Mac.
- `base/fm1-base`: la plataforma (MPL-2.0, con felucca-bsp adentro), como submódulo.

## Probarlo

    zsh simulador/compilar.sh app/pruebas/basica.txt
    python3 -I simulador/demo.py && zsh simulador/compilar.sh app/pruebas/demo.txt     # salida/demo.wav y capturas

## Controles

| Control | Qué hace |
| --- | --- |
| Teclas | Tocan (en SEQ, las 16 blancas son los pasos y las 4 primeras negras eligen pista) |
| PRESET | LEAD, BASS, PAD, PLUCK (en SEQ, el sonido de la pista de notas) |
| K1 K2 K3 K4 | Filtro, resonancia, eco, repeticiones |
| ALGORITHM | BPM |
| PLAY / REC | Arranca y para / graba lo que tocás en la pista de notas |
| SEQ / HOME | Entra y sale del secuenciador |
| OCT- OCT+ / SAVE | Octava / guarda |

## Compilar el .fwsc

Una sola vez: Podman (`brew install podman`, `podman machine init`) y `sh base/fm1-base/tools/setup_toolchain.sh --only
jieli,ac79-sdk`. Después, con `podman machine start` hecho:

    base/fm1-base/.venv/bin/python base/fm1-base/tools/build.py app      # app/build/kiframe.fwsc

Las tipografías necesitan FriBidi (`brew install fribidi`, o una copia de `libfribidi` en `DYLD_FALLBACK_LIBRARY_PATH`).

## Falta

1. Probarlo en un FM-1 y medir cuánto procesador usa.
2. Para publicarlo: licencia, web, repo y captura en `fm1.toml`.
