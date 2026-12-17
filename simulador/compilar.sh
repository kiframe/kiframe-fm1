#!/bin/zsh
# Compila el simulador propio (solo hace falta el clang de la Mac). Con un guion, además lo corre (2 minutos como mucho).
#   zsh simulador/compilar.sh [app/pruebas/basica.txt]
set -e
cd "${0:A:h}/.."
mkdir -p salida
cc -O2 -ffp-contract=off -std=gnu11 -Wall -Wextra -Wno-unused-parameter ${=SANEAR} -DPLAT_HOST -Iapp -Ibase/fm1-base/include -o salida/sim simulador/sim.c app/motor.c
[[ -n "$1" ]] && perl -e 'alarm 120; exec @ARGV' ./salida/sim "$1" salida
exit 0
