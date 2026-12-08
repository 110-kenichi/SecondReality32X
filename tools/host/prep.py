"""Data files for the host harnesses, made from assets/ (the original's
files). Usage: python3 prep.py OUTDIR NAME...   NAME: sin circle font32 w12
  sin      sin.bin      assets/techno/SIN1024.INC, 1024 int16 little-endian
  circle   circle.bin, circle2.bin   the data records (OMF LEDATA/LIDATA
           A0/A1) of assets/techno/_CIRCLE.OBK, _CIRCLE2.OBK (= the C++
           version's KOE_Data.cpp circle[], circle2[])
  font32   font32.bin   assets/credits/FONA.INC, 32 rows of 1500 bytes
  w12      W1DTA.BIN, W2DTA.BIN   copies of assets/coman/
"""
import os, re, shutil, struct, sys

A = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'assets')


def inc_values(path, kw):
    v = []
    for line in open(path, encoding='latin1'):
        line = line.split(';')[0].strip()
        if line.lower().startswith(kw):
            v += [int(x) for x in re.split(r'[,\s]+', line[len(kw):].strip()) if x]
    return v


def omf_data(path):
    o = open(path, 'rb').read()
    i, out = 0, bytearray()
    while i < len(o):
        t = o[i]
        n = struct.unpack('<H', o[i + 1:i + 3])[0]
        body = o[i + 3:i + 3 + n - 1]
        if t in (0xA0, 0xA1):
            if t == 0xA0:
                off, d = struct.unpack('<H', body[1:3])[0], body[3:]
            else:
                off, d = struct.unpack('<I', body[1:5])[0], body[5:]
            if len(out) < off + len(d):
                out += bytes(off + len(d) - len(out))
            out[off:off + len(d)] = d
        i += 3 + n
    return bytes(out)


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    for name in sys.argv[2:]:
        if name == 'sin':
            t = inc_values(os.path.join(A, 'techno', 'SIN1024.INC'), 'dw')[:1024]
            open(os.path.join(out, 'sin.bin'), 'wb').write(struct.pack('<1024h', *t))
        elif name == 'circle':
            for f, b in (('_CIRCLE.OBK', 'circle.bin'), ('_CIRCLE2.OBK', 'circle2.bin')):
                open(os.path.join(out, b), 'wb').write(omf_data(os.path.join(A, 'techno', f)))
        elif name == 'font32':
            v = inc_values(os.path.join(A, 'credits', 'FONA.INC'), 'db')[:32 * 1500]
            open(os.path.join(out, 'font32.bin'), 'wb').write(bytes(v))
        elif name == 'w12':
            for f in ('W1DTA.BIN', 'W2DTA.BIN'):
                shutil.copy(os.path.join(A, 'coman', f), out)
        else:
            sys.exit('unknown: ' + name)


main()
