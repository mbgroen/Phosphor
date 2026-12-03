#!/usr/bin/env python3
"""Test pictures for tests/rdp_clipboard_test.sh, with no dependencies.

  make_test_picture.py <width> <height> <out.png> <out.bmp>
  make_test_picture.py --compare <a.png|a.bmp> <b.png|b.bmp>   (exit 0 if the pixels match)

Pixels missing from the end of a truncated BMP are skipped (with a note).
Reads and writes 24/32-bit uncompressed BMP and 8-bit RGB/RGBA PNG only.
"""
import struct
import sys
import zlib


def pixel(x, y):
    return (x * 3 & 255, y * 5 & 255, (x ^ y) & 255)


def write_png(path, w, h, rows):
    def chunk(t, d):
        return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    raw = b''.join(b'\0' + b''.join(bytes(p) for p in row) for row in rows)
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
                + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))


def write_bmp(path, w, h, rows):
    stride = (w * 3 + 3) & ~3
    bits = b''.join(b''.join(bytes(p[::-1]) for p in row).ljust(stride, b'\0') for row in reversed(rows))
    with open(path, 'wb') as f:
        f.write(b'BM' + struct.pack('<IHHI', 54 + len(bits), 0, 0, 54)
                + struct.pack('<IiiHHIIiiII', 40, w, h, 1, 24, 0, len(bits), 2835, 2835, 0, 0) + bits)


def read(path):
    d = open(path, 'rb').read()
    if d[:2] == b'BM':
        offset = struct.unpack('<I', d[10:14])[0]
        w, h = struct.unpack('<ii', d[18:26])
        bpp = struct.unpack('<H', d[28:30])[0] // 8
        stride = (w * bpp + 3) & ~3
        short = offset + stride * abs(h) - len(d)
        if short > 0:
            # xrdp 0.9 builds the file from the RDP data and loses its last 14 bytes.
            print('note: %s is %d bytes short; missing pixels are not compared' % (path, short), file=sys.stderr)
        rows = []
        for r in range(abs(h)):
            base = offset + r * stride
            rows.append([tuple(d[base + x * bpp:base + x * bpp + 3][::-1]) if base + x * bpp + 3 <= len(d) else None
                         for x in range(w)])
        if h > 0:
            rows.reverse()
        return w, abs(h), rows
    if d[:4] == b'\x89PNG':
        pos, idat, w = 8, b'', 0
        while pos < len(d):
            n, t = struct.unpack('>I4s', d[pos:pos + 8])
            body = d[pos + 8:pos + 8 + n]
            if t == b'IHDR':
                w, h, depth, ctype = struct.unpack('>IIBB', body[:10])
                if depth != 8 or ctype not in (2, 6):
                    raise SystemExit('unsupported PNG')
                bpp = 3 if ctype == 2 else 4
            elif t == b'IDAT':
                idat += body
            pos += 12 + n
        raw, stride, prev, rows = zlib.decompress(idat), w * bpp, bytearray(w * bpp), []
        for r in range(h):
            f, line = raw[r * (stride + 1)], bytearray(raw[r * (stride + 1) + 1:(r + 1) * (stride + 1)])
            for i in range(stride):
                a = line[i - bpp] if i >= bpp else 0
                b, c = prev[i], prev[i - bpp] if i >= bpp else 0
                if f == 1: line[i] = (line[i] + a) & 255
                elif f == 2: line[i] = (line[i] + b) & 255
                elif f == 3: line[i] = (line[i] + (a + b) // 2) & 255
                elif f == 4:
                    p = a + b - c
                    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                    line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
            rows.append([tuple(line[x * bpp:x * bpp + 3]) for x in range(w)])
            prev = line
        return w, h, rows
    raise SystemExit('unknown picture format: ' + path)


if sys.argv[1] == '--compare':
    a, b = read(sys.argv[2]), read(sys.argv[3])
    same = a[:2] == b[:2] and all(p is None or q is None or p == q
                                  for ra, rb in zip(a[2], b[2]) for p, q in zip(ra, rb))
    if not same:
        print('pictures differ: %dx%d vs %dx%d' % (a[0], a[1], b[0], b[1]), file=sys.stderr)
        sys.exit(1)
else:
    w, h = int(sys.argv[1]), int(sys.argv[2])
    rows = [[pixel(x, y) for x in range(w)] for y in range(h)]
    write_png(sys.argv[3], w, h, rows)
    write_bmp(sys.argv[4], w, h, rows)
