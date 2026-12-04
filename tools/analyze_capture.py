#!/usr/bin/env python3
"""Pixel analysis of an ares capture of the stage-1 test screen.

usage: analyze_capture.py capture.png

Prints numbers only (the image itself is not meant to be looked at):
- where the 320x200 image is in the capture and the black space around it
- which CPU drew each image line (M = master/red, S = slave/blue)
- the measurement text, decoded with the 5x7 font of sh/text.c
"""
import os
import re
import sys
from PIL import Image

im = Image.open(sys.argv[1]).convert('RGB')
W, H = im.size
px = im.load()


def kind(c):
    r, g, b = c
    if r > 200 and g > 200 and b > 200:
        return 'T'          # text
    if r < 24 and g < 24 and b < 24:
        return '.'          # black (also the text background, palette 2)
    if r > b + 30:
        return 'M'          # master (red)
    if b > r + 30:
        return 'S'          # slave (blue)
    return '?'


def row_major(y, xs):
    ks = [kind(px[x, y]) for x in xs]
    return max('MS.T?', key=ks.count)


# image rows: capture rows whose majority is master or slave colour
probe = range(W // 4, W - 4, 3)
rows = [y for y in range(H) if row_major(y, probe) in 'MS']
if not rows:
    print('no test pattern found')
    sys.exit(1)
y0, y1 = rows[0], rows[-1]
cols = [x for x in range(W) if kind(px[x, (y0 + y1) // 2]) in 'MS']
x0, x1 = cols[0], cols[-1]
sx = (x1 - x0 + 1) / 320.0
sy = (y1 - y0 + 1) / 200.0
print(f'capture {W}x{H}; image x {x0}..{x1} y {y0}..{y1}; '
      f'pixel {sx:.3f} x {sy:.3f}')
below = [y for y in range(y1 + 1, H) if row_major(y, probe) == '.']
print(f'black above the image: {y0 / sy:.1f} lines; below: {len(below) / sy:.1f} lines '
      '(32X 224-line picture: 12 + 200 + 12; ares adds its own border)')


def at(ix, iy):
    return px[int(x0 + (ix + 0.5) * sx), int(y0 + (iy + 0.5) * sy)]


seq = ''
for iy in range(200):
    ks = [kind(at(ix, iy)) for ix in range(320)]
    seq += max('MS', key=ks.count) if ks.count('M') + ks.count('S') else '.'
print('owner per image line (M master, S slave):')
for i in range(0, 200, 50):
    print(f'  {i:3d}: {seq[i:i + 50]}')
runs = re.findall(r'M+|S+|\.+', seq)
print('runs:', ' '.join(f'{r[0]}{len(r)}' for r in runs[:24]), '...' if len(runs) > 24 else '')

# decode the measurement text (sh/text.c: 5x7 glyphs at 2x in 12x18 cells,
# glyph row r at cell rows 2+2r, column k at cell columns 2k; sh/master.c
# draws up to six lines at x 4, y 2 / 20 / 38 / 56 / 74 / 92)
src = open(os.path.join(os.path.dirname(__file__), '..', 'sh', 'text.c')).read()
font = {}
for ch, rows_ in re.findall(r"\{'(.)', \{([^}]*)\}\}", src):
    font[tuple(int(v, 16) for v in rows_.split(','))] = ch


def read_text(tx, ty, n=26):
    out = ''
    for c in range(n):
        x = tx + c * 12
        if x + 12 > 320:
            break
        bits = []
        for r in range(7):
            v = 0
            for k in range(5):
                if kind(at(x + 2 * k, ty + 2 + 2 * r)) == 'T':
                    v |= 0x10 >> k
            bits.append(v)
        out += font.get(tuple(bits), '?')
    return out.rstrip()


for ty in (2, 20, 38, 56, 74, 92):
    print(f'text line y={ty:2d}: "{read_text(4, ty)}"')
