#!/usr/bin/env python3
"""Build the ROM data area (build/data.bin) placed at DATA_BASE by fixrom.py.

usage: make_data.py <out data.bin> <work dir>

Layout (common/sound_ipc.h): 'SRD1', u32 count, then per entry
u32 rom offset, u32 size, u8 pan mask, 3 pad bytes; then the files.

MUSIC0 (and MUSIC1, entry 5, the same way without the tempo patch)
- source: assets/music/MUSIC0.S3M = reference/SecondReality/MAIN/MUSIC0.S3M
  (the module of the original demo, order list with its 0xFE / 0xFF entries)
- pattern data descrambled first (decode_patterns)
- initial tempo patched to 120 as the original does after loading:
  MAIN/STARTMUS.C:257  module[50]=0x78;  (S3M header byte 0x32 = initial tempo)
- converted with tools/s3m_convert.py (copied from SecondReality-A1200)
- pan mask from the S3M channel settings (header 0x40 + channel):
  ST3 settings 0..7 = left, 8..15 = right

BEGPIC
- source: assets/images/SRTITLE.UP = reference/SecondReality/BEG/SRTITLE.UP
  (the picture BEG.C draws), see convert_picture_400
"""
import os
import struct
import subprocess
import sys

DATA_BASE = 0x00040000        # common/sound_ipc.h
MD_ROM_LIMIT = 0x00080000     # 68000 fixed window: ROM 0..512K
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)

out_path, work = sys.argv[1], sys.argv[2]
os.makedirs(work, exist_ok=True)


def decode_patterns(s3m):
    """The original's pattern data is scrambled: byte i of each packed
    pattern (i counted from the pattern's length word, i >= 2) is stored
    XOR ((i << 2) ^ i) & 0xFF. STMIK descrambles it when loading
    (SecondReality-A1200 docs/ROADMAP.md 10.1: "(si<<2)^si"). Checked
    2026-12-05: after this, MUSIC0.S3M and MUSIC1.S3M equal the standard
    versions (A1200 assets/music/MUSIC0_std.s3m, MUSIC1_std.s3m) byte for
    byte except the order list (the original's, with 0xFE / 0xFF, kept).
    Before this fix the packed rows were read scrambled: wrong notes,
    instruments and commands."""
    ordn, insn, patn = struct.unpack_from('<HHH', s3m, 0x20)
    pp = struct.unpack_from('<%dH' % patn, s3m, 0x60 + ordn + 2 * insn)
    for p in pp:
        if not p:
            continue
        o = p * 16
        ln = struct.unpack_from('<H', s3m, o)[0]
        for i in range(2, ln):
            s3m[o + i] ^= ((i << 2) ^ i) & 0xFF


def convert_music(name, src, tempo_patch):
    s3m = bytearray(open(os.path.join(ROOT, src), 'rb').read())
    assert s3m[0x2C:0x30] == b'SCRM', src
    decode_patterns(s3m)
    if tempo_patch is not None:
        s3m[0x32] = tempo_patch
    tmp = os.path.join(work, name + '.s3m')
    srm = os.path.join(work, name + '.srm')
    open(tmp, 'wb').write(s3m)
    subprocess.run([sys.executable, os.path.join(HERE, 's3m_convert.py'), tmp, srm],
                   check=True, stdout=subprocess.DEVNULL)
    data = open(srm, 'rb').read()
    os.remove(tmp)
    os.remove(srm)
    pan = 0
    for ch in range(8):
        setting = s3m[0x40 + ch]
        assert setting < 16, f'{name}: channel {ch} setting {setting:#x} is not L1..R8'
        if setting >= 8:
            pan |= 1 << ch
    # SRM header (big-endian): samples_off at +28; every instrument length must
    # stay below 65536 so 16.16 positions do not overflow (A1200 MixVoice.pos)
    (magic, nord, nins, npat, nch, speed, tempo, mvol, _pad,
     o_ord, o_ins, o_pat, o_smp) = struct.unpack_from('>IHHHBBBBHIIII', data, 0)
    assert magic == 0x53524D31
    for i in range(nins):
        length = struct.unpack_from('>L', data, o_ins + 48 * i + 32)[0]
        assert length < 65536, f'{name}: instrument {i} length {length}'
    print(f'{name}: {len(data)} bytes, orders {nord}, instruments {nins}, '
          f'patterns {npat}, speed {speed}, tempo {tempo}, pan mask {pan:#04x}')
    return data, pan, o_smp


sys.path.insert(0, HERE)
from readp import readp  # noqa: E402


def convert_picture_400(name, src):
    """An original 320x400 picture (*.UP, BEG/READP.C) for a 320x200 part:
    palette as stored (VGA 0..63, 768 bytes) + 200 lines.
    The 400-line parts are shown at half height (design doc, 2026-12-04).
    Each new line is the filtered pair of lines 2y, 2y+1 (user instruction
    2026-12-05: shrink with a filter, not by dropping lines): the two
    pixels' colours averaged (box filter, the same as bilinear for an exact
    2:1), then the nearest colour (6-bit RGB distance) among the colour
    numbers the picture already uses. No new colours: the parts fade by
    colour number (setpalarea), so every pixel keeps a colour the fade knows.
    Measured 2026-12-05: mean error 0.24, at most 4.6 (6-bit units);
    SRTITLE 1.5 %, END/PIC 2.1 % of pixels off by more than 2."""
    w, h, cols, pal, rows = readp(open(os.path.join(ROOT, src), 'rb').read())
    assert (w, h) == (320, 400), (name, w, h)
    pal = pal + bytes(768 - len(pal))
    rgb = [tuple(pal[3 * i:3 * i + 3]) for i in range(256)]
    used = sorted(set(b for r in rows for b in r))
    cache = {}
    pix = bytearray()
    for y in range(200):
        for a, b in zip(rows[2 * y], rows[2 * y + 1]):
            if a == b:
                pix.append(a)
                continue
            key = (a, b) if a < b else (b, a)
            if key not in cache:
                avg = [(rgb[a][k] + rgb[b][k]) / 2 for k in range(3)]
                cache[key] = min(used, key=lambda c: sum((rgb[c][k] - avg[k]) ** 2
                                                         for k in range(3)))
            pix.append(cache[key])
    print(f'{name}: 320x400 -> 320x200 (2-line box filter), {cols} colours')
    return pal + bytes(pix), 0, None   # read by the SH2 only


def raw_file(name, src, size=None, nul=False):
    """A file used as it is by the SH2 (size checked when given)."""
    data = open(os.path.join(ROOT, src), 'rb').read()
    assert size is None or len(data) == size, (name, len(data))
    print(f'{name}: {len(data)} bytes')
    return data + (b'\0' if nul else b''), 0, None


def inc_words(name, src, count):
    """An assembler table of `dw` words (e.g. DOTS/SIN1024.INC) as big-endian
    s16, for the SH2."""
    import re
    words = []
    for line in open(os.path.join(ROOT, src), encoding='ascii'):
        line = line.split(';')[0].strip()
        if line.lower().startswith('dw'):
            words += [int(v) for v in re.split(r'[,\s]+', line[2:].strip()) if v]
    assert len(words) == count, (name, len(words))
    print(f'{name}: {count} words')
    return struct.pack('>%dh' % count, *words), 0, None


def inc_bytes(srcs):
    """`db` / `dw` lines of assembler include files, in order, as bytes
    (dw little-endian, as TASM)."""
    import re
    out = bytearray()
    for src in srcs:
        for line in open(os.path.join(ROOT, src), encoding='latin1'):
            line = line.split(';')[0].strip()
            m = re.match(r'(?i)(db|dw)\s+(.*)', line)
            if not m:
                continue
            vals = [int(v) for v in re.split(r'[,\s]+', m.group(2)) if v]
            if m.group(1).lower() == 'db':
                out += bytes(v & 255 for v in vals)
            else:
                for v in vals:
                    out += bytes((v & 255, (v >> 8) & 255))
    return out


def alku_picture(name, srcs):
    """ALKU's hzpic (INCLUDE.ASM:8-12 links HOI.IN0 + HOI.IN1, not HOI.U,
    whose palette differs in 9 bytes): palette (+16, 768 bytes 0..63), then
    the 150 rows of 640 pixels that MAIN.C outline() reads (+784, rows
    0..74 then 75..149, ASMYT.ASM:58-104)."""
    data = inc_bytes(srcs)
    assert len(data) >= 784 + 150 * 640, (name, len(data))
    print(f'{name}: palette + 640x150')
    return bytes(data[16:784] + data[784:784 + 150 * 640]), 0, None


def alku_font(name, src):
    """ALKU's font (INCLUDE.ASM:15-17 FONA.INC): 30 rows of 1500 bytes,
    values 0..3 (MAIN.C:169-182 turns them into 0x40, 0x80, 0xC0)."""
    data = inc_bytes([src])
    assert len(data) == 30 * 1500 + 1, (name, len(data))   # one byte more
    print(f'{name}: 1500x30')
    return bytes(data[:30 * 1500]), 0, None


def clx_part(name, src, pal_at, pix_at, pal_len, pix_len):
    """Parts of a .CLX / .SCI picture (READ2.PAS:110-121: palette at +10,
    pixels at +778): the palette (if pal_at) then the pixels, so the pixels
    start 4-byte aligned for 32-bit reads (768 + entry start)."""
    data = open(os.path.join(ROOT, src), 'rb').read()
    out = b''
    if pix_at is None:
        pix_at, pal_len = pal_at, 0
    else:
        out = data[pal_at:pal_at + pal_len]
    out += data[pix_at:pix_at + pix_len]
    assert len(out) == pal_len + pix_len, (name, len(out))
    print(f'{name}: {len(out)} bytes')
    return out, 0, None


def le_words(name, src, count):
    """A DOS file of little-endian 16-bit words as big-endian s16."""
    data = open(os.path.join(ROOT, src), 'rb').read()
    assert len(data) == 2 * count, (name, len(data))
    print(f'{name}: {count} words')
    return struct.pack('>%dh' % count, *struct.unpack('<%dh' % count, data)), 0, None


def le_words_s8(name, src, count):
    """A DOS file of little-endian 16-bit words whose values fit s8, as
    bytes (COMAN W1DTA / W2DTA: -33..41 and -56..63)."""
    data = open(os.path.join(ROOT, src), 'rb').read()
    assert len(data) == 2 * count, (name, len(data))
    vals = struct.unpack('<%dh' % count, data)
    assert all(-128 <= v < 128 for v in vals), name
    print(f'{name}: {count} words as bytes')
    return bytes(v & 255 for v in vals), 0, None


def coman_w2small(name, src, w2src):
    """3DSINFLD W2 from WAVE.H (COMAN/MAIN.C:191-195): w2[u] =
    (wavesin[(5u >> 5) & 1023] / 5 + wavesin[(u >> 4) & 1023] / 6) * 7 / 9
    (C division: toward 0). 4096 bytes, s8: [0..179] T[j] = (j - 84) * 7 / 9,
    [1024 + k] wavesin[k] / 5 + 40, [3072 + k] wavesin[k] / 6 + 44, so that
    w2[u] = T[a[1024 + k1] + a[3072 + k2]] (sh/coman_col.S, COMAN_A). Checked
    here against W2DTA.BIN, all 32768 values."""
    import re
    txt = open(os.path.join(ROOT, src), encoding='ascii').read()
    ws = [int(v) for v in re.findall(r'-?\d+', txt)]
    assert len(ws) == 1024, (name, len(ws))
    def cdiv(a, b):
        q = abs(a) // abs(b)
        return q if (a < 0) == (b < 0) else -q
    out = bytearray(4096)
    for j in range(180):
        out[j] = cdiv((j - 84) * 7, 9) & 255
    for k in range(1024):
        a, b = cdiv(ws[k], 5) + 40, cdiv(ws[k], 6) + 44
        assert -128 <= a < 128 and -128 <= b < 128
        out[1024 + k] = a & 255
        out[3072 + k] = b & 255
    w2 = struct.unpack('<32768h', open(os.path.join(ROOT, w2src), 'rb').read())
    sb = lambda v: v - 256 if v > 127 else v
    for u in range(32768):
        k1, k2 = (5 * u >> 5) & 1023, (u >> 4) & 1023
        j = sb(out[1024 + k1]) + sb(out[3072 + k2])
        assert 0 <= j < 180, (u, j)
        assert sb(out[j]) == w2[u], (name, u)
        assert w2[u] == cdiv((cdiv(ws[k1], 5) + cdiv(ws[k2], 6)) * 7, 9)
    print(f'{name}: 4096 bytes, W2DTA.BIN matched')
    return bytes(out), 0, None


def coman_loop(name, src):
    """COMAN/THELOOP.INC (made by DOLOOP.C; the .inc, not DOLOOP.C, is what
    3DSINFLD.EXE links): every block _@seekJ checked against its template,
    then per block (j = 0..63 one step, j = 64, 66 .. 190 two steps) the
    constants: s16 bx add, s16 dx add, u32 eax add, big-endian. The same as
    the C++ version's Parts/COMAN/COMAN_Data.cpp kBlocks (checked
    2026-12-06)."""
    import re
    lines = [l.strip() for l in open(os.path.join(ROOT, src), encoding='latin1')]
    i = lines.index('theloop PROC FAR')
    assert lines[i + 10:i + 12] == ['xor eax,eax', 'mov ecx,0EC00FFFAh'], name
    body = lines[i + 12:]
    out = bytearray()
    k = 0
    while True:
        j = int(re.match(r'_@seek(\d+):', body[k]).group(1))
        if j == 192:
            break
        m = 1 if j < 64 else 2
        bxa = int(re.match(r'add bx,(-?\d+)$', body[k + 5]).group(1))
        dxa = int(re.match(r'lea dx,\[bx\+(\d+)\]$', body[k + 8]).group(1))
        inc = int(re.match(r'add eax,0([0-9A-F]{8})h$', body[k + 11]).group(1), 16)
        t = [f'_@seek{j}:', f'add si,ds:theloop_xsina{m}', 'mov bx,fs:[si]',
             f'add di,ds:theloop_ysina{m}', 'add bx,gs:[di]', f'add bx,{bxa}',
             'cmp ax,bx', f'jge short _@seeko{j}', f'lea dx,[bx+{dxa}]',
             'shr dl,1', f'_@hit{j}:']
        for w in range(3):
            t += [f'add eax,0{inc:08X}h', 'adc ax,0',
                  'mov es:[bp%s],dl' % ('' if w == 0 else '-%d' % (160 * w))]
            if w < 2:
                t += ['cmp ax,bx', f'jge short _@seek{w + 1}a{j}']
        t += ['add ecx,01E000000h', 'adc cx,0', 'sub bp,160*3', 'cmp ax,bx',
              f'jge short _@seeko{j}', f'jmp _@hit{j}', f'_@seek2a{j}:',
              'sub bp,160', 'add ecx,00A000000h', f'_@seek1a{j}:',
              'adc ecx,00A000000h', 'adc cx,0', 'sub bp,160', f'_@seeko{j}:',
              'add eax,ecx'] + (['adc eax,ecx'] if m == 2 else []) + ['adc ax,-1']
        assert body[k:k + len(t)] == t, (name, j)
        out += struct.pack('>hhI', bxa, dxa, inc)
        k += len(t)
    assert body[k:k + 4] == ['_@seek192:', '_@seekr192:', 'ret', 'theloop ENDP'], name
    assert len(out) == 128 * 8, name
    print(f'{name}: 128 blocks')
    return bytes(out), 0, None


def lens_picture(name, exb, final):
    """LNS&ZOOM: LENS.EXB's palette (768 bytes at 16, 0..63) and the release
    picture (64000 bytes). LENS.EXB's own picture is an earlier one (no
    pentagram on the forehead); LENSPIC.FINAL is the release picture, the
    same bytes as the C++ version's Parts/LENS/LENS_MAIN_Data.cpp
    lensexbBase from 784 (checked 2026-12-06; 2058 pixels differ from
    LENS.EXB, x 129..211, y 33..91)."""
    e = open(os.path.join(ROOT, exb), 'rb').read()
    pic = open(os.path.join(ROOT, final), 'rb').read()
    assert len(e) == 64784 and len(pic) == 64000, (name, len(e), len(pic))
    print(f'{name}: palette + 320x200')
    return e[16:784] + pic, 0, None



def plz_rata(name, src):
    """PLZPART's spline path buu (SPLINE.ASM:7-8 INCLUDE 'rata.inc'): rows
    of 8 dw (tx, ty, dis, kx, ky, kz, ls_kx, ls_ky; RATA.INC:7), kkk = 100
    and REPT 100 of the last row, as big-endian s16 (the same values as the
    C++ version's PLZ_Data.cpp buu, checked 2026-12-06)."""
    import re
    rows, rept = [], None
    for line in open(os.path.join(ROOT, src), encoding='latin1'):
        line = line.split(';')[0].strip()
        if not line:
            continue
        m = re.match(r'(?i)rept\s+(\d+)', line)
        if m:
            rept = (int(m.group(1)), [])
            continue
        if line.lower() == 'endm':
            rows += rept[1] * rept[0]
            rept = None
            continue
        m = re.match(r'(?i)dw\s+(.*)', line)
        if m:
            row = [int(eval(v.strip(), {'kkk': 100})) for v in m.group(1).split(',')]
            assert len(row) == 8, (name, row)
            (rept[1] if rept else rows).append(row)
    assert len(rows) == 136, (name, len(rows))
    print(f'{name}: {len(rows)} rows')
    return struct.pack('>%dh' % (8 * len(rows)), *[v for r in rows for v in r]), 0, None


def plz_kuva(name):
    """PLZPART's cube texture, made as PLZFILL.C initvect does (:28-31
    sini[a] = (int)(sin(a / 1024.0 * M_PI * 4) * 127), C truncation; no
    value is near an integer except the exact 0 / +-127, checked
    2026-12-06): kuva1[y][x] = sini[(y * 4 + sini[x * 2]) & 511] / 4 + 32
    for y < 64 (:57-62; kuva2, kuva3 are the same + 64, + 128), then the
    128 rows of dist1, one byte each as every x is the same (:64-65
    dist1[y][x] = sini[y * 8] / 3, as a char)."""
    import math
    def tdiv(a, b):                     # C division (toward zero)
        q = abs(a) // abs(b)
        return q if (a < 0) == (b < 0) else -q
    sini = [int(math.sin(a / 1024.0 * math.pi * 4) * 127) for a in range(1524)]
    out = bytearray()
    for y in range(64):
        for x in range(256):
            out.append(tdiv(sini[(y * 4 + sini[x * 2]) & 511], 4) + 32)
    for y in range(128):
        out.append(tdiv(sini[y * 8], 3) & 255)
    print(f'{name}: 256x64 + 128')
    return bytes(out), 0, None


def be_words_of_bytes(name, srcs, count):
    """`db` bytes of an include file read as little-endian words (as the
    original's `int far sinit[]` over them), as big-endian s16."""
    data = inc_bytes(srcs)
    assert len(data) >= 2 * count, (name, len(data))
    print(f'{name}: {count} words')
    return struct.pack('>%dh' % count, *struct.unpack('<%dh' % count, bytes(data[:2 * count]))), 0, None


def raw_bytes(name, srcs, count):
    """`db` bytes of include files as they are."""
    data = inc_bytes(srcs)
    assert len(data) == count, (name, len(data))
    print(f'{name}: {count} bytes')
    return bytes(data), 0, None


def c_array(name, src, count):
    """A C initializer { a, b, ... } (e.g. PLZPART/PTAU.PRE) as bytes."""
    import re
    vals = [int(v) for v in re.findall(r'-?\d+', open(os.path.join(ROOT, src), encoding='latin1').read())]
    assert len(vals) == count, (name, len(vals))
    print(f'{name}: {count} bytes')
    return bytes(v & 255 for v in vals), 0, None


def jp_picture(name, src):
    """JPLOGO's ICEKNGDM.UP (JP.C:181-200) as the rows the zoom reads:
    palette as stored (768, 0..63) + 200 rows of 186 bytes. JP.C: row[y] =
    picture columns 70..253 (184 bytes), row[y][184] = 65, and colour 0 in
    the 184 bytes -> 64 (palette[64] is set to black). The 400 rows are
    shrunk to 200 as the other 400-line pictures (convert_picture_400: each
    new row is the 2-line box filter of rows 2y, 2y + 1, nearest colour among
    the colours the 184 bytes use). Byte 185 = 0: the zoom table's "0" pixels
    (jp_zoom)."""
    w, h, cols, pal, rows = readp(open(os.path.join(ROOT, src), 'rb').read())
    assert (w, h) == (320, 400), (name, w, h)
    pal = pal + bytes(768 - len(pal))
    rgb = [tuple(pal[3 * i:3 * i + 3]) for i in range(256)]
    rr = [bytes(64 if b == 0 else b for b in r[70:254]) + bytes([65]) for r in rows]
    used = sorted(set(b for r in rr for b in r[:184]))   # (65 only in byte 184)
    cache = {}
    out = bytearray(pal)
    for y in range(200):
        for a, b in zip(rr[2 * y], rr[2 * y + 1]):
            if a == b:
                out.append(a)
                continue
            key = (a, b) if a < b else (b, a)
            if key not in cache:
                avg = [(rgb[a][k] + rgb[b][k]) / 2 for k in range(3)]
                cache[key] = min(used, key=lambda c: sum((rgb[c][k] - avg[k]) ** 2
                                                         for k in range(3)))
            out.append(cache[key])
        out.append(0)
    print(f'{name}: 184 + 1 columns x 400 -> 200 rows (2-line box filter), colours {used}')
    return bytes(out), 0, None


def jp_zoom(name, src):
    """JPLOGO/ZOOM.INC (the zoom routines ASM.ASM _linezoom calls through
    zoomt[a & ~1], a <= 318) run here on symbols: what each routine writes
    to the 320 pixels of a line. Unchained VGA: byte o, plane p = pixel
    4o + p; out dx,al (dx = 3C5h) sets the planes a byte write goes to.
    Entry (_linezoom): ax = 0, all planes. Every routine writes pixels
    32..287 exactly (checked here), each either row byte n (0..184) or 0.
    Out: 160 bytes, the routine of zoomt entry i (a = 2i), then 256 bytes a
    routine: the row byte of pixels 32..287, 185 for 0 (jp_picture)."""
    import re
    table, routines, cur = [], {}, None
    for ln in open(os.path.join(ROOT, src), encoding='ascii'):
        ln = ln.strip()
        m = re.match(r'dw OFFSET @(zoom\d+)$', ln)
        if m:
            table.append(m.group(1))
            continue
        m = re.match(r'@(zoom\d+):$', ln)
        if m:
            cur = m.group(1)
            routines[cur] = []
            continue
        if cur and ln:
            routines[cur].append(ln)
    assert len(table) == 160, len(table)
    names = sorted(routines, key=lambda t: int(t[4:]))
    maps = []
    for nm in names:
        al = ah = ('k', 0)
        mask = 15
        pix = [None] * 320
        def st(o, v):
            for pl in range(4):
                if mask >> pl & 1:
                    pix[4 * o + pl] = v
        for ins in routines[nm]:
            if ins == 'ret':
                break
            m = re.match(r'mov es:\[di\+(\d+)\],(ax|al|ah)$', ins)
            if m:
                o = int(m.group(1))
                if m.group(2) == 'ax':
                    st(o, al)
                    st(o + 1, ah)
                else:
                    st(o, al if m.group(2) == 'al' else ah)
                continue
            m = re.match(r'mov (al|ah),ds:\[si\+(\d+)\]$', ins)
            if m:
                if m.group(1) == 'al':
                    al = ('s', int(m.group(2)))
                else:
                    ah = ('s', int(m.group(2)))
                continue
            m = re.match(r'mov al,(\d+)$', ins)
            if m:
                al = ('k', int(m.group(1)))
                continue
            if ins == 'out dx,al':
                assert al[0] == 'k'
                mask = al[1]
                continue
            if ins == 'xor al,al':
                al = ('k', 0)
                continue
            if ins == 'xor ah,ah':
                ah = ('k', 0)
                continue
            raise SystemExit(f'{src}: {nm}: {ins}')
        assert all(v is None for v in pix[:32] + pix[288:]), nm
        mp = bytearray()
        for v in pix[32:288]:
            assert v is not None, nm
            if v[0] == 'k':
                assert v[1] == 0, nm
                mp.append(185)
            else:
                assert v[1] <= 184, nm
                mp.append(v[1])
        maps.append(bytes(mp))
    out = bytes(names.index(t) for t in table) + b''.join(maps)
    print(f'{name}: {len(names)} routines, {len(out)} bytes')
    return out, 0, None


def cred_font(name, src):
    """CREDITS' font (INCLUDE.ASM font = FONA.INC; MAIN.C:27 font[32][1500],
    values 0..9, colours 0..9 = grey 7 a, MAIN.C:226-251). MAIN.C init
    (:184-207): fonap / fonaw of the characters of fonaorder (the next run
    of columns with a pixel, from the column after the last), space: 1468, 8.
    The text is shown at half height (320x200 for the 320x400 virtual
    screen) like ALKU's: each row is the average of rows 2y, 2y + 1, half
    rounded up (sh/part_alku.c). Text lines start at y = 16 + 42 k (even),
    so halving the font is halving the text.
    Out: fonap 256 x u16 (big-endian), fonaw 256 x u8, 16 x 1500."""
    data = inc_bytes([src])
    assert len(data) >= 32 * 1500, (name, len(data))
    font = [data[y * 1500:(y + 1) * 1500] for y in range(32)]
    order = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/?!:,.\"()+-'
    col = lambda x: any(font[y][x] for y in range(32))
    fonap, fonaw = [0] * 256, [0] * 256
    x = 0
    for ch in order:
        if x >= 1500:
            break
        while x < 1500 and not col(x):
            x += 1
        b = x
        while x < 1500 and col(x):
            x += 1
        fonap[ord(ch)] = b
        fonaw[ord(ch)] = x - b
    fonap[32], fonaw[32] = 1500 - 32, 8
    out = struct.pack('>256H', *fonap) + bytes(fonaw)
    for y in range(16):
        out += bytes((a + b + 1) >> 1 for a, b in zip(font[2 * y], font[2 * y + 1]))
    print(f'{name}: 1500x32 -> 1500x16, {sum(1 for w in fonaw if w)} characters')
    return out, 0, None


def obk_data(src, size):
    """The data of an OMF object file (TECHNO/_CIRCLE.OBK, made by
    INCBIN): its LEDATA records (0xA0: segment, offset, bytes) in place.
    Checked 2026-12-07: the same bytes as the C++ version's
    Parts/TECHNO/KOE_Data.cpp circle / circle2."""
    o = open(os.path.join(ROOT, src), 'rb').read()
    out = bytearray(size)
    i = 0
    while i < len(o):
        t = o[i]
        n = struct.unpack('<H', o[i + 1:i + 3])[0]
        body = o[i + 3:i + 3 + n - 1]          # (without the checksum)
        if t == 0xA0:
            off = struct.unpack('<H', body[1:3])[0]
            out[off:off + len(body) - 3] = body[3:]
        i += 3 + n
    return out


def techno_c3(name, src):
    """TECHNO's _circle (KOEA.ASM / KOEB.ASM init_interference, bltline
    0103h: planes 0..2, 40 bytes each a row, 200 rows; MSB = left pixel):
    the colour 0..7 of each pixel, 320x200 bytes (the part mirrors it into
    the 640x400 page: x >= 320 -> 639 - x, y >= 200 -> 399 - y)."""
    d = obk_data(src, 24000)
    out = bytearray()
    for y in range(200):
        for x in range(320):
            v = 0
            for p in range(3):
                if d[y * 120 + p * 40 + (x >> 3)] & (0x80 >> (x & 7)):
                    v |= 1 << p
            out.append(v)
    print(f'{name}: 320x200 colours 0..7')
    return bytes(out), 0, None


def techno_ov(name, src):
    """TECHNO's _circle2 (KOEA.ASM init_interference, bltline 0401h): the
    page row as the overlay reads it, 640 bits (80 bytes, MSB first):
    bits 0..319 the row, 320..639 the row mirrored (bltlinerev, flip8)."""
    d = obk_data(src, 8000)
    out = bytearray()
    for y in range(200):
        row = d[y * 40:y * 40 + 40]
        rev = bytes(int(f'{b:08b}'[::-1], 2) for b in row[::-1])
        out += row + rev
    print(f'{name}: 200 rows of 640 bits')
    return bytes(out), 0, None


def visu_object(d):
    """reference/SecondReality/VISU/VISU.C vis_loadobject's chunk file with
    every field the SH2 reads turned big-endian, layout unchanged: chunk
    length (u32), VERS / VERT / NORM counts (u16), VERT vlist (s32 x, y, z,
    s16 normal, RESERVED: CD.H s_vlist), NORM nlist (4 x s16), POLY records
    (CD.H polydata: bytes sides, flags, color, RESERVED as they are, then
    the normal and the vertex words), ORD0 / ORDE polylists (words)."""
    d = bytearray(d)
    def sw(o, n, f):                       # n items of struct format f
        sz = struct.calcsize('<' + f)
        d[o:o + n * sz] = struct.pack('>' + f * n, *struct.unpack('<' + f * n, d[o:o + n * sz]))
    p = 0
    while True:
        tag = bytes(d[p:p + 4])
        ln = struct.unpack('<I', d[p + 4:p + 8])[0]
        sw(p + 4, 1, 'I')
        q = p + 8
        assert q % 4 == 0, 'chunk data not 4-byte aligned'
        if tag == b'END ':
            break
        if tag == b'VERS':
            sw(q, ln // 2, 'H')
        elif tag == b'VERT':
            vn = struct.unpack('<H', d[q:q + 2])[0]
            assert ln == 4 + 16 * vn
            sw(q, 2, 'H')
            sw(q + 4, vn, 'iiihh')
        elif tag == b'NORM':
            nn = struct.unpack('<H', d[q:q + 2])[0]
            assert ln == 4 + 8 * nn
            sw(q, 2 + 4 * nn, 'h')
        elif tag == b'POLY':
            r = 2                          # after the zero word (CD.H)
            while r < ln and d[q + r]:
                sides = d[q + r]
                sw(q + r + 4, 1 + sides, 'H')
                r += 6 + 2 * sides
        elif tag[:3] == b'ORD':
            sw(q, ln // 2, 'H')
        elif tag != b'NAME':
            raise ValueError(tag)
        p = q + ln
    return bytes(d)


def visu_scene(name, prefix, nobj):
    """A VISU scene (U2A.C / U2E.C): prefix.00M (materials: palette at 16,
    object list at LONGAT(4)), prefix.0AB (the animation stream, U2x.0AA
    lists only scene 1 = 0AB for both), prefix.001..nobj (visu_object).
    The 00M's u32 at 4 and its words from there on big-endian; the stream
    raw (read byte by byte). Blob: u32 n, n x (u32 offset, u32 length),
    files 4-byte aligned: [0] 00M, [1] 0AB, [2 + i] object i + 1."""
    m = bytearray(open(os.path.join(ROOT, prefix + '.00M'), 'rb').read())
    at = struct.unpack('<I', m[4:8])[0]
    m[4:8] = struct.pack('>I', at)
    nw = (len(m) - at) // 2
    m[at:at + 2 * nw] = struct.pack('>%dh' % nw, *struct.unpack('<%dh' % nw, m[at:at + 2 * nw]))
    aa = open(os.path.join(ROOT, prefix + '.0AA'), 'rb').read()
    assert struct.unpack('<4h', aa) == (1, 0, -1, -1), aa
    files = [bytes(m), open(os.path.join(ROOT, prefix + '.0AB'), 'rb').read()]
    for i in range(1, nobj + 1):
        files.append(visu_object(open(os.path.join(ROOT, '%s.%03d' % (prefix, i)), 'rb').read()))
    head = 4 + 8 * len(files)
    out = bytearray(struct.pack('>I', len(files)))
    body = bytearray()
    for f in files:
        out += struct.pack('>II', head + len(body), len(f))
        body += f + b'\0' * ((-len(f)) % 4)
    print(f'{name}: {len(files)} files, {head + len(body)} bytes')
    return bytes(out + body), 0, None


entries = [
    convert_music('music0', 'assets/music/MUSIC0.S3M', 0x78),   # 0 DATA_MUSIC0
    convert_picture_400('begpic', 'assets/images/SRTITLE.UP'),  # 1 sh/part_beglogo.c
    convert_picture_400('endpic', 'assets/images/END_PIC.UH'),  # 2 sh/part_endlogo.c (END/PIC.UH)
    # 3, 4 sh/part_endscrl.c: final font 25 x 1550, values 0..3 (C++ version
    # Parts/ENDSCRL/ENDSCRL_MAIN_Data.cpp endscrl_font, Unlicense; same bytes as
    # the A1200 port's assets/endscrl/endscrl_font.bin, checked 2026-12-05) and
    # the text reference/SecondReality/MAIN/DATA/ENDSCROL.TXT (read by
    # ENDSCRL.EXE at run time, MAIN.C:101; the buffer after it is 0, MAIN.C:52)
    raw_file('endfont', 'assets/endscrl/endscrl_font.bin', 25 * 1550),
    raw_file('endtext', 'assets/endscrl/endscrol.txt', nul=True),
    # 5 DATA_MUSIC1: reference/SecondReality/MAIN/MUSIC1.S3M, no tempo patch
    # (STARTMUS.C:259-262 loads it as it is)
    convert_music('music1', 'assets/music/MUSIC1.S3M', None),
    # 6 sh/part_minvball.c: reference/SecondReality/DOTS/SIN1024.INC
    inc_words('dotsin', 'assets/dots/SIN1024.INC', 1024),
    # 7, 8 sh/part_tunneli.c: reference/SecondReality/TUNNELI/TUNNEL.DAT
    # (pcalc[138][64] of x, y words, TUN10.PAS:18,104) and SINIT.DAT (sinit
    # 4097 + cosit 2049 words, SINGEN.PAS; TUN10.PAS:102-103), little-endian
    # words from DOS turned into big-endian s16 for the SH2
    le_words('tunnel', 'assets/tunneli/TUNNEL.DAT', 138 * 64 * 2),
    le_words('sinit', 'assets/tunneli/SINIT.DAT', 4097 + 2049),
    # 9..13 sh/part_mntscrl.c: reference/SecondReality/FOREST (READ2.PAS =
    # MNTSCRL.EXE, MAKEOB.BAT); the same bytes as the C++ version's
    # Parts/FOREST/Forest_Data.cpp (checked 2026-12-05)
    clx_part('hillback', 'assets/forest/HILLBACK.CLX', 10, 778, 768, 64000),
    clx_part('o2', 'assets/forest/O2.SCI', 778, None, None, 31 * 640),
    le_words('posi1', 'assets/forest/POS1.DAT', 25088 // 2),
    le_words('posi2', 'assets/forest/POS2.DAT', 25064 // 2),
    le_words('posi3', 'assets/forest/POS3.DAT', 25114 // 2),
    # 14..18 sh/part_rayscrl.c: reference/SecondReality/WATER (DEMO.PAS =
    # RAYSCRL.EXE, MAKEOB.BAT / BKR.PAS / MIEK.PAS / T1..T3.PAS); the same
    # bytes as the C++ version's Parts/WATER/Water_Data.cpp (checked
    # 2026-12-05). MIEKKA.SCI: palette + the 400 x 34 text (DEMO.PAS:108-109)
    clx_part('bkg', 'assets/water/BKG.CLX', 10, 778, 768, 64000),
    clx_part('miekka', 'assets/water/MIEKKA.SCI', 10, 778, 768, 400 * 34),
    le_words('wat1', 'assets/water/WAT1.DAT', 23096 // 2),
    le_words('wat2', 'assets/water/WAT2.DAT', 23034 // 2),
    le_words('wat3', 'assets/water/WAT3.DAT', 27818 // 2),
    # 19, 20 sh/part_pam.c: reference/SecondReality/PAM/OUT.ANI (ANIM.C
    # packframe output; the same bytes as OUT.IN0..4 that INCLUDE.ASM links
    # as memblock, checked 2026-12-06) and PAL.PAL (= PAL.INC, 768 bytes
    # 0..63, checked 2026-12-06). The C++ version's Parts/PAM/OUTTAA_Data.cpp
    # pam_memblock starts with the same bytes.
    raw_file('pamani', 'assets/pam/OUT.ANI', 324625),
    raw_file('pampal', 'assets/pam/PAL.PAL', 768),
    # 21, 22 sh/part_alku.c: reference/SecondReality/ALKU (MAIN.C =
    # ALKU.EXE; INCLUDE.ASM hzpic and font)
    alku_picture('alkupic', ['assets/alku/HOI.IN0', 'assets/alku/HOI.IN1']),
    alku_font('alkufont', 'assets/alku/FONA.INC'),
    # 23..28 sh/part_lens.c: reference/SecondReality/LENS (MAIN.C + ASM.ASM =
    # LNS&ZOOM.EXE; DOOBJS.BAT links LENS.EX0..EX4, EXP, EXB). The tables and
    # the path are the same bytes as the C++ version's LENS_MAIN_Data.cpp
    # (checked 2026-12-06). LENS.EX4 (dorow3) is not used (sh/part_lens.c).
    lens_picture('lenspic', 'assets/lens/LENS.EXB', 'assets/lens/LENSPIC.FINAL'),
    raw_file('lensex0', 'assets/lens/LENS.EX0', 215),
    le_words('lensex1', 'assets/lens/LENS.EX1', 19588 // 2),
    le_words('lensex2', 'assets/lens/LENS.EX2', 6860 // 2),
    le_words('lensex3', 'assets/lens/LENS.EX3', 1538 // 2),
    le_words('lensexp', 'assets/lens/LENS.EXP', 18864 // 2),
    # 29..36 sh/part_plz.c: reference/SecondReality/PLZPART (PLZPART.EXE:
    # ASMYT.ASM psini / lsini4 / lsini16, PLZ.C ptau, INCLUDE.ASM sinit,
    # SPLINE.ASM buu / splinecoef). The same values as the C++ version's
    # Parts/PLZ/PLZ_Data.cpp (checked 2026-12-06).
    raw_bytes('plzpsini', ['assets/plz/PSINI.INC'], 16384),
    inc_words('plzlsini4', 'assets/plz/LSINI4.INC', 8192),
    inc_words('plzlsini16', 'assets/plz/LSINI16.INC', 8192),
    c_array('plzptau', 'assets/plz/PTAU.PRE', 129),
    be_words_of_bytes('plzsinit', ['assets/plz/SINIT.INC'], 1287),
    inc_words('plzspline', 'assets/plz/SPLINE.INC', 1024),
    plz_rata('plzbuu', 'assets/plz/RATA.INC'),
    plz_kuva('plzkuva'),
    # 37, 38 sh/part_coman.c: reference/SecondReality/COMAN W1DTA.BIN /
    # W2DTA.BIN (MAIN.C:9-12 w1dta / w2dta, made by its CALCW12 code), the
    # same bytes as the C++ version's Parts/COMAN/COMAN_Data.cpp (checked
    # 2026-12-06), as s8
    le_words_s8('comanw1', 'assets/coman/W1DTA.BIN', 32768),
    le_words_s8('comanw2', 'assets/coman/W2DTA.BIN', 32768),
    coman_loop('comanloop', 'assets/coman/THELOOP.INC'),     # 39
    # 40..42 sh/part_jplogo.c: reference/SecondReality/JPLOGO (JP.C +
    # ASM.ASM = JPLOGO.EXE, MAKEFILE). ICEKNGDM.UP is the same bytes as the
    # C++ version's Parts/JPLOGO/JP_Data.cpp jl_pic (checked 2026-12-06).
    # SIN1024.INC is JPLOGO's own: entry 256 is 255 (DOTS' and the C++
    # version's common table: 256).
    jp_picture('jppic', 'assets/jplogo/ICEKNGDM.UP'),
    jp_zoom('jpzoom', 'assets/jplogo/ZOOM.INC'),
    inc_words('jpsin', 'assets/jplogo/SIN1024.INC', 1024),
    # 43, 44 sh/part_cred.c: the 21 pictures as the C++ version's
    # Parts/CREDITS/CREDITS_MAIN_Data.cpp credits_pic1..18 (16 header + 768
    # palette + 160x100; the final ones: the repository's PICS/*.LBM are
    # older, 7 of them other pictures, SecondReality-A1200
    # tools/credits_prepare.py 2026-11-15) and reference/SecondReality/
    # CREDITS/FONA.INC (the same values as the C++ credits_font)
    raw_file('crpics', 'assets/credits/credits_pics.bin', 21 * 16784),
    cred_font('crfont', 'assets/credits/FONA.INC'),
    # 45..48 sh/part_techno.c: reference/SecondReality/TECHNO (KOE.C +
    # KOEA.ASM + KOEB.ASM = TECHNO.EXE, MAKEFILE). TROLL.UP is the same
    # bytes as the C++ version's Blob_Data.cpp troll.up (checked 2026-12-07).
    techno_c3('techc3', 'assets/techno/_CIRCLE.OBK'),
    techno_ov('techov', 'assets/techno/_CIRCLE2.OBK'),
    inc_words('techsin', 'assets/techno/SIN1024.INC', 1024),
    convert_picture_400('troll', 'assets/techno/TROLL.UP'),
    # 49, 50 sh/part_glenz.c: reference/SecondReality/GLENZ (MAIN.C + VEC.ASM
    # + MATH.ASM + NEW.ASM + ZOOMER.C = GLENZ.EXE, MAKEFILE). FC.UH (the
    # floor: 16-byte header, palette 768, 320x200; _FC.OBK links it as fc,
    # MAIN.C:300-311) is the same bytes as the C++ version's GLENZ_DATA.cpp
    # fc, and MATHSIN.INC's 4500 words (sintable16 900 + costable16 3600,
    # MATH.ASM:7) its sintable16 / costable16 (checked 2026-12-07). sin1024
    # is SIN1024.INC (ZOOM.ASM:28-29), the same bytes as TECHNO's: entry 47.
    raw_file('glenzfc', 'assets/glenz/FC.UH', 64784),
    inc_words('glenzsin', 'assets/glenz/MATHSIN.INC', 4500),
    # 51..53 sh/part_u2a.c, sh/part_u2e.c, sh/visu.c: reference/SecondReality/
    # VISU (C/U2A.C, C/U2E.C + the VISU library). The scene files are
    # reference/SecondReality/MAIN/DATA/U2A.* / U2E.*, U2ABG.UH is VISU/C's
    # (U2A.C bg[]: 16-byte header, palette 768, 320x200).
    visu_scene('u2a', 'assets/u2a/U2A', 3),
    raw_file('u2abg', 'assets/u2a/U2ABG.UH', 64784),
    visu_scene('u2e', 'assets/u2e/U2E', 42),
    # 54, 55 sh/visu.c: reference/SecondReality/VISU/AVISTAN.INC (_avistan,
    # vid_cameraangle) and AFILLDIV.INC (_afilldiv, drawfill_grd), ADATA.ASM
    inc_words('visutan', 'assets/visu/AVISTAN.INC', 256),
    inc_words('visudiv', 'assets/visu/AFILLDIV.INC', 512),
    # 56 sh/part_coman.c COMAN_A: W2 from reference/SecondReality/COMAN/WAVE.H
    # (MAIN.C:191-195), checked against W2DTA.BIN
    coman_w2small('comanw2s', 'assets/coman/WAVE.H', 'assets/coman/W2DTA.BIN'),
]

head = 8 + 12 * len(entries)
first = (head + 15) & ~15          # files start 16-byte aligned
body = bytearray()
dir_ = bytearray(struct.pack('>II', 0x53524431, len(entries)))
for data, pan, read_end in entries:
    rom = DATA_BASE + first + len(body)
    # everything before the samples is read by the 68000: below 512 KB
    # through the fixed window, or from 512 KB on inside one MB through the
    # bank window (common/sound_ipc.h)
    if read_end is not None:
        def readable(r):
            e = r + read_end
            return e <= MD_ROM_LIMIT or (r >= MD_ROM_LIMIT and r >> 20 == (e - 1) >> 20)
        if not readable(rom):
            # start at the next MB (then inside one bank) or at 512 KB
            nxt = max(MD_ROM_LIMIT, (rom + 0xFFFFF) & ~0xFFFFF) if rom >= MD_ROM_LIMIT \
                else MD_ROM_LIMIT
            body += b'\0' * (nxt - rom)
            rom = nxt
        assert readable(rom), f'song header/patterns at {rom:#x} not readable by the 68000'
    dir_ += struct.pack('>IIB3x', rom, len(data), pan)
    body += data + b'\0' * ((-len(data)) % 16)
out = dir_ + b'\0' * (first - head) + body
open(out_path, 'wb').write(out)
print(f'{out_path}: {len(out)} bytes at ROM {DATA_BASE:#x}')
