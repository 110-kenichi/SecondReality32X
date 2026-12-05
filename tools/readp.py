#!/usr/bin/env python3
"""Decoder for the original's packed pictures (*.UP), read by BEG/READP.C.

Format (little-endian, READP.C:1-60):
  header: int magic, int wid, int hig, int cols, int add  (16-bit each)
  palette: cols * 3 bytes at offset 16 (VGA DAC values, 0..63)
  rows from offset add * 16: per row a 16-bit byte count, then that many
  bytes of RLE: a byte with bit 7 set = repeat the next byte (b & 0x7F)
  times, otherwise the byte itself is one pixel.
"""
import struct


def readp(data):
    magic, wid, hig, cols, add = struct.unpack_from('<5H', data, 0)
    pal = bytes(data[16:16 + cols * 3])
    rows = []
    pos = add * 16
    for _ in range(hig):
        n = struct.unpack_from('<H', data, pos)[0]
        pos += 2
        src = data[pos:pos + n]
        pos += n
        out = bytearray()
        i = 0
        while i < len(src):
            b = src[i]
            i += 1
            if b & 0x80:
                out += bytes([src[i]]) * (b & 0x7F)
                i += 1
            else:
                out.append(b)
        rows.append(bytes(out))
    return wid, hig, cols, pal, rows


if __name__ == '__main__':
    import sys
    w, h, c, pal, rows = readp(open(sys.argv[1], 'rb').read())
    print(w, h, c, max(pal), {len(r) for r in rows})
