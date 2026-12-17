# Kiframe Synth para el M-VAVE FM-1

El synth de kiframe.xyz reescrito en C para el FM-1. **Prototipo:** corre en un simulador en la Mac; todavía no se
compiló para el aparato ni se instaló en ninguno.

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

## Falta antes de instalarlo

1. Compilarlo con fm1-base (el compilador de JieLi, en Docker o Podman) y medir cuánto procesador usa.
2. Un `id_prefix` propio en `fm1.toml`.
3. Saber qué chip de memoria trae el FM-1 (Puya o UC25HQ80) y hacer antes una copia completa de su memoria.
