#!/usr/bin/env python3
"""Finish the 32X ROM image.

usage: fixrom.py <in.bin> <data.bin> <out.32x>

- appends the data area (tools/make_data.py) at DATA_BASE (common/sound_ipc.h);
  the SH2 program must end below it
- pads the image to a multiple of 8 KiB (as marsdev 32x-skeleton does with dd)
- writes the ROM end address (header 0x1A4) = size - 1
- checks that the header checksum word (0x18E) is 0: the 68000 security code
  in md/start.s skips the checksum compare when it is 0
- checks the fixed offsets the boot code relies on
"""
import struct
import sys

DATA_BASE = 0x00040000     # common/sound_ipc.h

src, data, dst = sys.argv[1], sys.argv[2], sys.argv[3]
rom = bytearray(open(src, 'rb').read())
assert len(rom) <= DATA_BASE, f'SH2 program is {len(rom):#x} bytes, data area starts at {DATA_BASE:#x}'
rom += b'\0' * (DATA_BASE - len(rom))
rom += open(data, 'rb').read()
assert len(rom) <= 0x400000, 'ROM over 4 MB (SH2 sees 0x02000000..0x023FFFFF)'
pad = (-len(rom)) % 8192
rom += b'\0' * pad

assert rom[0x100:0x108] == b'SEGA 32X', 'header must start with "SEGA 32X" at 0x100'
assert rom[0x18E:0x190] == b'\0\0', 'checksum word at 0x18E must be 0'
assert rom[0x3C0:0x3D0] == b'SECOND REALITY  ', 'MARS header must be at 0x3C0'
assert rom[0x3F0:0x3F4] == bytes.fromhex('287CFFFF'), '68000 security code must be at 0x3F0'

struct.pack_into('>I', rom, 0x1A4, len(rom) - 1)
open(dst, 'wb').write(rom)
print(f'{dst}: {len(rom)} bytes')
