#!/bin/sh
# Compila el firmware: ./build.sh [--release X.Y]  (los argumentos son los de base/fm1-base/tools/build.py)
set -e
cd "$(dirname "$0")"
PY=python3; [ -x base/fm1-base/.venv/bin/python ] && PY=base/fm1-base/.venv/bin/python
[ -d salida/lib ] && DYLD_FALLBACK_LIBRARY_PATH="$PWD/salida/lib" && export DYLD_FALLBACK_LIBRARY_PATH
exec "$PY" base/fm1-base/tools/build.py app "$@"
