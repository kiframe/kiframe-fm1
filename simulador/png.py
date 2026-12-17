# SPDX-License-Identifier: MPL-2.0
# Pasa una captura del simulador (.ppm de 240 × 240) a PNG: python3 -I simulador/png.py salida/banda-2.ppm docs/card.png
import struct, sys, zlib
px = open(sys.argv[1], 'rb').read()[-240 * 240 * 3:]
crudo = b''.join(b'\0' + px[i * 720:(i + 1) * 720] for i in range(240))
def trozo(t, b): return struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
open(sys.argv[2], 'wb').write(b'\x89PNG\r\n\x1a\n' + trozo(b'IHDR', struct.pack('>2I5B', 240, 240, 8, 2, 0, 0, 0)) + trozo(b'IDAT', zlib.compress(crudo, 9)) + trozo(b'IEND', b''))
