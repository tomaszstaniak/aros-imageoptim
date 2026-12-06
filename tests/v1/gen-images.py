#!/usr/bin/env python3
"""Deterministic large test images without external modules: PNGs written with zlib.
gen-images.py <dir>: big-rgb.png (1600x1200, gradients with mild noise, filter 0),
alpha.png (800x600 RGBA with transparent areas)."""
import os, random, struct, sys, zlib

def png(path, w, h, rows, ctype):
    def chunk(t, d):
        return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    raw = b''.join(b'\0' + r for r in rows)
    data = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, ctype, 0, 0, 0))
    data += chunk(b'IDAT', zlib.compress(raw, 1)) + chunk(b'IEND', b'')
    open(path, 'wb').write(data)

d = sys.argv[1]
os.makedirs(d, exist_ok=True)
rnd = random.Random(20261205)
w, h = 1600, 1200
rows = []
for y in range(h):
    r = bytearray()
    for x in range(w):
        n = rnd.randrange(4)
        r += bytes(((x * 255 // w + n) & 255, (y * 255 // h + n) & 255, ((x + y) * 255 // (w + h)) & 255))
    rows.append(bytes(r))
png(os.path.join(d, 'big-rgb.png'), w, h, rows, 2)
w, h = 800, 600
rows = []
for y in range(h):
    r = bytearray()
    for x in range(w):
        inside = (x - 400) ** 2 + (y - 300) ** 2 < 250 ** 2
        r += bytes((x * 255 // w, 128, y * 255 // h, 255 if inside else 0))
    rows.append(bytes(r))
png(os.path.join(d, 'alpha.png'), w, h, rows, 6)
