"""Bitmap decoding and PNG and WAV output. Standard library only."""

import struct
import zlib

PALETTE = [(0, 0, 0), (0, 0, 205), (205, 0, 0), (205, 0, 205), (0, 205, 0), (0, 205, 205),
           (205, 205, 0), (205, 205, 205), (0, 0, 0), (0, 0, 255), (255, 0, 0), (255, 0, 255),
           (0, 255, 0), (0, 255, 255), (255, 255, 0), (255, 255, 255)]
CLEAR = (96, 60, 110)


class Image:
    def __init__(self, w, h, fill=CLEAR):
        self.w, self.h = w, h
        self.px = [[fill] * w for _ in range(h)]

    def put(self, x, y, c):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.px[y][x] = c

    def paste(self, other, x, y):
        for j, row in enumerate(other.px):
            for i, c in enumerate(row):
                if c != CLEAR:
                    self.put(x + i, y + j, c)

    def save(self, path, scale=1):
        raw = bytearray()
        for row in self.px:
            line = b'\0' + b''.join(bytes(c) * scale for c in row)
            raw += line * scale
        def chunk(tag, data):
            body = tag + data
            return struct.pack('>I', len(data)) + body + struct.pack('>I', zlib.crc32(body))
        with open(path, 'wb') as f:
            f.write(b'\x89PNG\r\n\x1a\n')
            f.write(chunk(b'IHDR', struct.pack('>IIBBBBB', self.w * scale, self.h * scale, 8, 2, 0, 0, 0)))
            f.write(chunk(b'IDAT', zlib.compress(bytes(raw), 9)))
            f.write(chunk(b'IEND', b''))


def sheet(images, columns=8, gap=4):
    """Lay images out in rows on one image."""
    rows = [images[i:i + columns] for i in range(0, len(images), columns)]
    width = max(sum(i.w + gap for i in r) for r in rows) + gap
    height = sum(max(i.h for i in r) + gap for r in rows) + gap
    out = Image(width, height)
    y = gap
    for r in rows:
        x = gap
        for i in r:
            out.paste(i, x, y)
            x += i.w + gap
        y += max(i.h for i in r) + gap
    return out


def bitmap(data, width, height, masked=False, bottom_up=False, black_ink=False):
    """1 bit per pixel. Masked data is (AND mask, OR data) pairs, one pair per byte column.
    A set bit is ink: white, or black on white paper with black_ink."""
    out = Image(width * 8, height)
    ink, paper = (PALETTE[0], PALETTE[15]) if black_ink else (PALETTE[15], PALETTE[0])
    step = 2 if masked else 1
    for row in range(height):
        y = height - 1 - row if bottom_up else row
        for col in range(width):
            p = (row * width + col) * step
            mask = data[p] if masked else 0
            bits = data[p + step - 1]
            for b in range(8):
                on = bits >> (7 - b) & 1
                if on:
                    out.put(col * 8 + b, y, ink)
                elif not mask >> (7 - b) & 1:
                    out.put(col * 8 + b, y, paper)
    return out


def colour(img, attrs, columns):
    """Apply one attribute byte per 8x8 cell."""
    for y in range(img.h):
        for x in range(img.w):
            a = attrs[y // 8 * columns + x // 8]
            bright = a >> 3 & 8
            img.px[y][x] = PALETTE[bright + (a & 7 if img.px[y][x] == PALETTE[15] else a >> 3 & 7)]
    return img


def screen_row(y):
    return (y & 0xC0) << 5 | (y & 7) << 8 | (y & 0x38) << 2


def display(data, attrs, rows=192):
    """Pixels in the ZX Spectrum display file order."""
    linear = b''.join(data[screen_row(y):screen_row(y) + 32] for y in range(rows))
    return colour(bitmap(linear, 32, rows), attrs, 32)


def wav(path, samples, rate):
    data = bytes(samples)
    with open(path, 'wb') as f:
        f.write(b'RIFF' + struct.pack('<I', 36 + len(data)) + b'WAVEfmt ')
        f.write(struct.pack('<IHHIIHH', 16, 1, 1, rate, rate, 1, 8))
        f.write(b'data' + struct.pack('<I', len(data)) + data)
