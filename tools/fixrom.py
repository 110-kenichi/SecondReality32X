#!/usr/bin/env python3
"""Finish the 32X ROM image.

usage: fixrom.py <in.bin> <out.32x>

- pads the image to a multiple of 8 KiB (as marsdev 32x-skeleton does with dd)
- writes the ROM end address (header 0x1A4) = size - 1
- checks that the header checksum word (0x18E) is 0: the 68000 security code
  in md/start.s skips the checksum compare when it is 0
- checks the fixed offsets the boot code relies on
"""
import struct
import sys

src, dst = sys.argv[1], sys.argv[2]
rom = bytearray(open(src, 'rb').read())
pad = (-len(rom)) % 8192
rom += b'\0' * pad

assert rom[0x100:0x108] == b'SEGA 32X', 'header must start with "SEGA 32X" at 0x100'
assert rom[0x18E:0x190] == b'\0\0', 'checksum word at 0x18E must be 0'
assert rom[0x3C0:0x3D0] == b'SECOND REALITY  ', 'MARS header must be at 0x3C0'
assert rom[0x3F0:0x3F4] == bytes.fromhex('287CFFFF'), '68000 security code must be at 0x3F0'

struct.pack_into('>I', rom, 0x1A4, len(rom) - 1)
open(dst, 'wb').write(rom)
print(f'{dst}: {len(rom)} bytes')
