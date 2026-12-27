"""Pasa a PNG lo que calcula render.cpp:  py topng.py <ancho> <alto> <entrada.raw> <salida.png> [opaca|sombra]

«sombra» apaga la sombra de un mando antes del borde de la imagen: si no, se vería cortada en cuadrado."""
import struct, sys, zlib
w, h = int(sys.argv[1]), int(sys.argv[2])
raw = open(sys.argv[3], 'rb').read()
mode = sys.argv[5] if len(sys.argv) > 5 else ''
opaque = mode == 'opaca'
n = 3 if opaque else 4
if opaque:
    raw = b''.join(raw[i:i + 3] for i in range(0, len(raw), 4))
if mode == 'sombra':
    raw = bytearray(raw)
    for y in range(h):
        for x in range(w):
            d = (((x + .5) / w * 2 - 1) ** 2 + ((y + .5) / h * 2 - 1) ** 2) ** .5
            k = max(0., min(1., (.99 - d) / .25))
            raw[(y * w + x) * 4 + 3] = round(raw[(y * w + x) * 4 + 3] * k * k * (3 - 2 * k))
    raw = bytes(raw)
rows = bytearray()
prev = bytes(w * n)
for y in range(h):
    line = raw[y * w * n:(y + 1) * w * n]
    rows.append(2)                                   # cada fila, como diferencia con la de arriba
    rows += bytes((a - b) & 255 for a, b in zip(line, prev))
    prev = line
def chunk(k, d): return struct.pack('>I', len(d)) + k + d + struct.pack('>I', zlib.crc32(k + d))
open(sys.argv[4], 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2 if opaque else 6, 0, 0, 0))
                              + chunk(b'IDAT', zlib.compress(bytes(rows), 9)) + chunk(b'IEND', b''))
