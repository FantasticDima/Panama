#!/usr/bin/env python3
"""Draws the Panama icon and home-menu banner.

The art is generated instead of hand-painted so it stays crisp at 48x48 and
can be tweaked without an image editor. Both files use the same coffee cup
and the same palette as the loader UI.

    python3 scripts/make-art.py

Outputs:
    vendor/nano-java/platform/3ds/cia/icon.png     48x48
    vendor/nano-java/platform/3ds/cia/banner.png   256x128
"""
import math
import os
import struct
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "vendor", "nano-java", "platform", "3ds", "cia")

NAVY = (0x00, 0x0a, 0x3c)
NAVY_HI = (0x00, 0x18, 0x64)
FRAME = (0x4a, 0x6a, 0xb0)
CUP = (0xe8, 0xe8, 0xf0)
CUP_SHADE = (0xa8, 0xa8, 0xbc)
INK = (0x08, 0x0c, 0x20)
COFFEE = (0xff, 0xb0, 0x00)
STEAM = (0xd8, 0xd8, 0xe8)
DIM = (0x88, 0x90, 0xb8)
AMBER = (0xff, 0xb0, 0x00)

# 5x7 uppercase font, only the letters the banner needs.
FONT = {
    "A": ("01110", "10001", "10001", "11111", "10001", "10001", "10001"),
    "D": ("11110", "10001", "10001", "10001", "10001", "10001", "11110"),
    "E": ("11111", "10000", "10000", "11110", "10000", "10000", "11111"),
    "F": ("11111", "10000", "10000", "11110", "10000", "10000", "10000"),
    "I": ("11111", "00100", "00100", "00100", "00100", "00100", "11111"),
    "J": ("00111", "00010", "00010", "00010", "00010", "10010", "01100"),
    "L": ("10000", "10000", "10000", "10000", "10000", "10000", "11111"),
    "M": ("10001", "11011", "10101", "10101", "10001", "10001", "10001"),
    "N": ("10001", "11001", "10101", "10011", "10001", "10001", "10001"),
    "O": ("01110", "10001", "10001", "10001", "10001", "10001", "01110"),
    "P": ("11110", "10001", "10001", "11110", "10000", "10000", "10000"),
    "R": ("11110", "10001", "10001", "11110", "10100", "10010", "10001"),
    "S": ("01111", "10000", "10000", "01110", "00001", "00001", "11110"),
    "T": ("11111", "00100", "00100", "00100", "00100", "00100", "00100"),
    "2": ("01110", "10001", "00001", "00010", "00100", "01000", "11111"),
    "3": ("11110", "00001", "00001", "01110", "00001", "00001", "11110"),
    " ": ("00000",) * 7,
}


class Canvas:
    def __init__(self, w, h, bg):
        self.w, self.h = w, h
        self.px = [[bg for _ in range(w)] for _ in range(h)]

    def set(self, x, y, c):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.px[y][x] = c

    def get(self, x, y):
        if 0 <= x < self.w and 0 <= y < self.h:
            return self.px[y][x]
        return None

    def rect(self, x, y, w, h, c):
        for yy in range(y, y + h):
            for xx in range(x, x + w):
                self.set(xx, yy, c)

    def line(self, x0, y0, x1, y1, c):
        steps = max(abs(x1 - x0), abs(y1 - y0), 1)
        for i in range(steps + 1):
            x = round(x0 + (x1 - x0) * i / steps)
            y = round(y0 + (y1 - y0) * i / steps)
            self.set(x, y, c)

    def poly(self, points, c):
        ys = [p[1] for p in points]
        for y in range(max(0, min(ys)), min(self.h, max(ys) + 1)):
            xs = []
            for i in range(len(points)):
                x0, y0 = points[i]
                x1, y1 = points[(i + 1) % len(points)]
                if y0 == y1:
                    continue
                if (y0 <= y < y1) or (y1 <= y < y0):
                    xs.append(x0 + (y - y0) * (x1 - x0) / (y1 - y0))
            xs.sort()
            for i in range(0, len(xs) - 1, 2):
                for x in range(math.ceil(xs[i]), math.floor(xs[i + 1]) + 1):
                    self.set(x, y, c)

    def ellipse(self, cx, cy, rx, ry, c, ring=None):
        for y in range(self.h):
            for x in range(self.w):
                d = ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2
                if d <= 1.0:
                    if ring is None or d >= ring:
                        self.set(x, y, c)

    def outline(self, color, inside):
        """Paints `color` around every pixel that satisfies inside()."""
        pts = [(x, y) for y in range(self.h) for x in range(self.w)
               if inside(self.px[y][x])]
        for x, y in pts:
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                n = self.get(x + dx, y + dy)
                if n is not None and not inside(n):
                    self.set(x + dx, y + dy, color)

    def text(self, x, y, s, scale, color, gap=1):
        cx = x
        for ch in s:
            g = FONT[ch]
            for gy, row in enumerate(g):
                for gx, bit in enumerate(row):
                    if bit == "1":
                        for sy in range(scale):
                            for sx in range(scale):
                                self.set(cx + gx * scale + sx,
                                         y + gy * scale + sy, color)
            cx += (5 + gap) * scale
        return cx - gap * scale


def cup(c, ox, oy, s):
    """Draws the coffee cup, `s` pixels per design unit, at (ox, oy)."""
    def P(x, y):
        return ox + x * s, oy + y * s

    def box(x, y, w, h, col):
        c.rect(ox + x * s, oy + y * s, w * s, h * s, col)

    # saucer
    c.ellipse(ox + 17.5 * s, oy + 31.5 * s, 16.5 * s, 3.0 * s, CUP_SHADE)
    c.ellipse(ox + 17.5 * s, oy + 31.0 * s, 15.0 * s, 2.2 * s, CUP)

    # handle (a ring, drawn before the body so it tucks behind the rim)
    c.ellipse(ox + 29.0 * s, oy + 21.5 * s, 5.0 * s, 6.0 * s, CUP, ring=0.55)

    # body
    c.poly([P(3, 14), P(28, 14), P(23, 29), P(8, 29)], CUP)
    # shade down the right side
    c.poly([P(23, 15), P(27, 15), P(23, 28), P(20, 28)], CUP_SHADE)
    # coffee
    c.poly([P(4, 15), P(27, 15), P(26, 18), P(5, 18)], COFFEE)

    # steam: three wavy lines
    for i, sx in enumerate((9, 16, 23)):
        for y in range(1, 13):
            off = math.sin((y + i * 2) / 1.9) * 1.2
            for w in range(2):
                box(round(sx + off) + w, y, 1, 1, STEAM)

    c.outline(INK, lambda col: col in (CUP, CUP_SHADE, COFFEE))


def icon():
    c = Canvas(48, 48, NAVY)
    # a quiet vignette so the icon is not a flat block
    for y in range(48):
        for x in range(48):
            if (x + y) % 6 == 0 and (x * 7 + y * 13) % 5 == 0:
                c.set(x, y, NAVY_HI)
    cup(c, 6, 8, 1)
    return c


def banner():
    c = Canvas(256, 128, NAVY)

    # scanlines
    for y in range(0, 128, 3):
        for x in range(256):
            c.set(x, y, (0x00, 0x08, 0x30))

    # frame
    c.rect(0, 0, 256, 2, FRAME)
    c.rect(0, 126, 256, 2, FRAME)
    c.rect(0, 0, 2, 128, FRAME)
    c.rect(254, 0, 2, 128, FRAME)

    cup(c, 16, 24, 2)

    c.text(102, 22, "PANAMA", 4, AMBER)
    c.rect(102, 58, 140, 1, FRAME)
    c.rect(102, 60, 140, 1, NAVY_HI)
    c.text(102, 68, "J2ME LOADER", 2, CUP)
    c.text(102, 92, "NINTENDO 3DS", 1, DIM)
    return c


def write_wav(path, seconds=0.5, rate=8000):
    """Writes the banner's silent tune.

    bannertool 1.2.2 refuses to build a banner without audio, and the 3DS
    banner format has a CWAV section anyway, so the home menu gets half a
    second of silence instead of a jingle.
    """
    frames = b"\x00\x00" * int(rate * seconds)
    hdr = b"RIFF" + struct.pack("<I", 36 + len(frames)) + b"WAVEfmt "
    hdr += struct.pack("<IHHIIHH", 16, 1, 1, rate, rate * 2, 2, 16)
    hdr += b"data" + struct.pack("<I", len(frames))

    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(hdr + frames)
    print("wrote %s (%0.1f s of silence)" % (path, seconds))


def write_png(path, canvas):
    rows = []
    for row in canvas.px:
        data = bytearray()
        for (r, g, b) in row:
            data += bytes((r, g, b, 255))
        rows.append(bytes(data))

    raw = b"".join(b"\x00" + r for r in rows)

    def chunk(tag, data):
        return (struct.pack(">I", len(data)) + tag + data +
                struct.pack(">I", zlib.crc32(tag + data) & 0xffffffff))

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", canvas.w, canvas.h, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9))
    png += chunk(b"IEND", b"")

    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(png)
    print("wrote %s (%dx%d)" % (path, canvas.w, canvas.h))


if __name__ == "__main__":
    write_png(os.path.join(OUT, "icon.png"), icon())
    write_png(os.path.join(OUT, "banner.png"), banner())
    write_wav(os.path.join(OUT, "banner.wav"))
