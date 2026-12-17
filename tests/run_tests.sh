#!/bin/sh
# Corre todos los guiones en el simulador, una vez normal y otra con los sanitizers. Solo hace falta un compilador de C.
set -e
cd "$(dirname "$0")/.."
mkdir -p salida
for s in "" "-fsanitize=address,undefined -fno-sanitize-recover=all -fno-sanitize=shift"; do
    ${CC:-cc} -O2 -ffp-contract=off -std=gnu11 -Wall -Wextra -Wno-unused-parameter $s -DPLAT_HOST -D_GNU_SOURCE -Iapp -Ibase/fm1-base/include \
        -o salida/pruebas simulador/sim.c app/motor.c -lm
    for g in basica mudos canciones gatito estilos; do ./salida/pruebas "app/pruebas/$g.txt" salida; done
    rm -f salida/*.rgb
done
