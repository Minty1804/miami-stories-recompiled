#!/usr/bin/env python3
"""Draws the launcher's icon (launcher.ico): a black palm on a tile of the UI's orange (launcher/ui/theme.h), flat as the
launcher itself. And the game's (src/vcs.ico, vcs.exe's): a striped golden sun going down behind the art deco towers of the
beach, by day, so the two programs don't look alike in Explorer or the taskbar. Standard library only.

    python launcher/make_icon.py            writes launcher/launcher.ico (16, 20, 24, 32, 40, 48, 64, 256 px),
                                            launcher/launcher.png (256 px: the Linux .desktop entry's icon) and
                                            src/vcs.ico (the same sizes)
    python launcher/make_icon.py --png DIR  also writes each size as DIR/launcher_<size>.png and DIR/game_<size>.png
    python launcher/make_icon.py --header OUT.h   only the X11 window icon (_NET_WM_ICON: 32, 64, 128 px as
                                            ARGB) as a C header - launcher/CMakeLists.txt runs it on Linux
    python launcher/make_icon.py --icns OUT.icns  only the macOS app icon (PNG entries 16 - 256 px) - the
                                            launcher's CMakeLists.txt runs it on macOS for VCSLauncher.app

Drawn here rather than kept as artwork, so the repository holds the source of every byte. Small sizes draw less: the palm
has fewer, thicker leaves; the game's scene no windows below 128 px, no towers below 24, and up to 64 px its edges and the
sun's stripes on whole pixels so they stay sharp.
"""
import math
import os
import struct
import sys
import zlib


def rgb(v):
    return ((v >> 16 & 255) / 255, (v >> 8 & 255) / 255, (v & 255) / 255)


def mix(a, b, t):
    return tuple(x + (y - x) * t for x, y in zip(a, b))


class Palette:
    def __init__(self, sky, sea, accent, accent_hi, skyline, lights, sun_top, far, sea_far):
        self.sky, self.sea, self.accent, self.accent_hi = rgb(sky), rgb(sea), rgb(accent), rgb(accent_hi)
        self.skyline, self.lights = rgb(skyline), rgb(lights)
        self.sun_top = mix(rgb(sun_top), self.accent_hi, 0.35)
        self.far = mix(self.skyline, self.sky, far)  # the towers in the haze
        self.sea_far = rgb(sea_far)                  # the sea at the icon's bottom edge


ORANGE, BLACK = rgb(0xFFAB00), rgb(0x131418)  # the launcher: theme.h's kAccent and kPage

# The game (vcs.exe): a plain white sky (the user's choice), amber towers, a sea that keeps enough colour at the bottom
# edge to stand apart from a white desktop or Explorer window
DAY = Palette(sky=0xFFFFFF, sea=0xFFC95C, accent=0xE59400, accent_hi=0xFFAB00, skyline=0x7A4A06, lights=0xFFF5DC,
              sun_top=0xFFE08A, far=0.4, sea_far=0xE08A00)
RADIUS = 0.19  # the rounded square's corners


def hash01(n):
    """The same 'random' numbers every time, in [0, 1)."""
    n &= 0xFFFFFFFF
    n ^= n >> 16
    n = (n * 0x7FEB352D) & 0xFFFFFFFF
    n ^= n >> 15
    n = (n * 0x846CA68B) & 0xFFFFFFFF
    n ^= n >> 16
    return (n & 0xFFFFFF) / 16777216


class Scene:
    """The game icon's shapes for one size, in [0, 1) units; edges on whole pixels when the icon is small."""

    def __init__(self, size, pal=DAY):
        self.size = size
        self.p = pal
        small = size <= 64
        q = (lambda v: round(v * size) / size) if small else (lambda v: v)
        self.horizon = q(0.70)
        self.sun = (0.5, self.horizon - 0.15, 0.33)
        # the sun's stripes: gaps that widen toward the horizon
        cx, cy, r = self.sun
        start, span = cy - r * 0.25, self.horizon - (cy - r * 0.25)
        self.gaps = []
        if small:  # whole rows of pixels, counted up from the horizon's line: one-pixel slices of sun between them
            rows = {16: [2, 4], 20: [2, 4], 24: [2, 4, 6], 32: [2, 3, 5, 7], 40: [2, 3, 5, 8],
                    48: [2, 3, 5, 6, 9], 64: [2, 3, 4, 6, 7, 10, 14]}[size]
            self.gaps = [(self.horizon - (k + 1) / size, self.horizon - k / size) for k in rows]
        else:
            bands = 5
            for k in range(bands):
                u0, u1 = k / bands, (k + 1) / bands
                gap = 0.2 + 0.5 * (u0 + u1) * 0.5
                y_at = lambda u: start + span * u * (1.35 - 0.35 * u)
                self.gaps.append((y_at(u0 + (u1 - u0) * (1 - gap)), y_at(u1)))
        # the towers in front, each (left, right, height, style): 0 flat, 1 stepped, 2 parapet, 3 crown and spire. The
        # tall one stands against the sun's left side, the low middle leaves its stripes clear
        h = self.horizon
        towers = [(0.07, 0.19, 0.15, 1), (0.185, 0.305, 0.31, 3), (0.30, 0.395, 0.12, 2),
                  (0.615, 0.725, 0.21, 1), (0.72, 0.835, 0.13, 2), (0.83, 0.94, 0.085, 0)]
        if size <= 20:  # too small for a skyline: the sun and the sea
            towers = []
        self.towers = []
        for left, right, height, style in towers:
            body = (q(left), q(h - height), q(right), h + 0.01)
            w, top = body[2] - body[0], body[1]
            parts = [body]
            if style == 1:
                parts += [(q(left + w * 0.14), q(top - height * 0.08), q(right - w * 0.14), top + 0.001),
                          (q(left + w * 0.30), q(top - height * 0.15), q(right - w * 0.30), top + 0.001)]
            elif style == 2:
                parts += [(q(left + w * 0.08), q(top - height * 0.04), q(right - w * 0.08), top + 0.001),
                          (q(left + w * 0.36), q(top - height * 0.10), q(right - w * 0.36), top + 0.001)]
            elif style == 3:
                spire = max(0.012, 1 / size)
                mid = (left + right) / 2
                parts += [(q(left + w * 0.18), q(top - height * 0.07), q(right - w * 0.18), top + 0.001),
                          (q(mid - spire / 2), q(top - height * 0.30), q(mid - spire / 2) + spire, top + 0.001)]
            self.towers.append((body, parts))
        # the far row in the haze: low, irregular, all along the horizon
        self.far = []
        x, i = 0.0, 0
        while x < 1 and size > 20:
            bw = 0.035 + 0.04 * hash01(i * 13 + 1)
            bh = (0.02 + 0.05 * hash01(i * 13 + 2)) * (0.3 + 0.7 * min(1.0, abs(x + bw / 2 - 0.5) / 0.22))
            self.far.append((x, h - bh, x + bw + 0.002, h + 0.01))
            x += bw
            i += 1
        # lit windows (large sizes): a grid on each tower, about a third on
        self.windows = []
        if size >= 128:
            ww, wh, gx, gy = 0.011, 0.015, 0.026, 0.034
            for b, ((x0, y0, x1, y1), _) in enumerate(self.towers):
                cols = int((x1 - x0 - 0.02) / gx)
                rows = int((h - y0 - 0.03) / gy)
                left = x0 + (x1 - x0 - (cols - 1) * gx - ww) / 2
                for row in range(rows):
                    for col in range(cols):
                        if hash01(b * 977 + row * 31 + col + 11) < 0.42:
                            wx, wy = left + col * gx, y0 + 0.03 + row * gy
                            a = 0.55 + 0.45 * hash01(b * 977 + row * 31 + col + 5003)
                            self.windows.append((wx, wy, wx + ww, wy + wh, a))
        # the sun on the sea: short lines, narrowing and fading with depth
        lines = 2 if size <= 20 else 3 if size <= 32 else 5 if small else 6
        self.reflection = []
        for i in range(lines):
            if small:
                y, th, a = q(h + (0.045 + 0.07 * i) * (0.30 / (h * 0.43))), max(0.018, 1 / size), 1 - 0.14 * i
                width = q(r * (1.5 - 0.22 * i) / 2) * 2
            else:  # closer together near the horizon, thinner and fainter going out
                y, th, a = h + 0.035 + 0.03 * i + 0.006 * i * i, 0.012 - 0.0008 * i, 0.85 - 0.11 * i
                width = r * (1.55 - 0.17 * i)
            self.reflection.append((y, th, width, a))


def inside(rect, x, y):
    return rect[0] <= x < rect[2] and rect[1] <= y < rect[3]


def pixel(S, x, y):
    """The game icon's colour at (x, y) in [0, 1), None outside its corners; supersampled by the caller."""
    r = RADIUS
    cx, cy = min(max(x, r), 1 - r), min(max(y, r), 1 - r)
    if (x - cx) ** 2 + (y - cy) ** 2 > r * r:
        return None
    h = S.horizon
    sx, sy, sr = S.sun
    d = math.hypot(x - sx, y - sy)
    P = S.p
    SEA, ACCENT, ACCENT_HI = P.sea, P.accent, P.accent_hi
    SKYLINE, LIGHTS, SUN_TOP, FAR = P.skyline, P.lights, P.sun_top, P.far
    if y < h:
        colour = P.sky
        if d < sr and not any(g0 <= y < g1 for g0, g1 in S.gaps):
            colour = mix(SUN_TOP, ACCENT, (y - (sy - sr)) / (h - (sy - sr)))
        for rect in S.far:
            if inside(rect, x, y):
                colour = FAR
        for body, parts in S.towers:
            if any(inside(p, x, y) for p in parts):
                colour = SKYLINE
        for (x0, y0, x1, y1, a) in S.windows:
            if x0 <= x < x1 and y0 <= y < y1:
                colour = mix(SKYLINE, LIGHTS, a)
        # the horizon's line of light
        line = max(0.012, 1.0 / S.size)
        if y >= h - line:
            colour = mix(colour, ACCENT, 0.85)
    else:
        t = (y - h) / (1 - h)
        colour = mix(SEA, P.sea_far, t)
        colour = mix(colour, ACCENT, 0.12 * math.exp(-abs(x - sx) / 0.12) * (1 - t))  # the sun's column on the water
        for (ly, th, width, a) in S.reflection:
            if ly <= y < ly + th and abs(x - sx) < width / 2:
                colour = mix(colour, mix(ACCENT_HI, ACCENT, 1 - a), a)
    return colour


def render_game(size):
    """The game's icon: (r, g, b, a) bytes, row by row."""
    S = Scene(size)
    n = 8 if size <= 64 else 3  # supersampling per side
    out = bytearray()
    for py in range(size):
        for px in range(size):
            acc = [0.0, 0.0, 0.0]
            cover = 0
            for sy in range(n):
                for sx in range(n):
                    c = pixel(S, (px + (sx + 0.5) / n) / size, (py + (sy + 0.5) / n) / size)
                    if c is not None:
                        for i in range(3):
                            acc[i] += c[i]
                        cover += 1
            out += bytes([int(min(1, acc[i] / cover) * 255 + 0.5) if cover else 0 for i in range(3)])
            out.append(int(cover * 255 / (n * n) + 0.5))
    return bytes(out)


def curve(a, b, c, t):
    """A point of the quadratic curve from a to c, pulled toward b."""
    return tuple((1 - t) ** 2 * p + 2 * t * (1 - t) * q + t * t * r for p, q, r in zip(a, b, c))


def blade(a, b, c, width):
    """A polygon along a curve, `width(t)` to each side of it."""
    left, right = [], []
    steps = 24
    for i in range(steps + 1):
        t = i / steps
        x, y = curve(a, b, c, t)
        x0, y0 = curve(a, b, c, max(0.0, t - 0.01))
        x1, y1 = curve(a, b, c, min(1.0, t + 0.01))
        d = math.hypot(x1 - x0, y1 - y0)
        nx, ny, w = (y0 - y1) / d, (x1 - x0) / d, width(t)
        left.append((x + nx * w, y + ny * w))
        right.append((x - nx * w, y - ny * w))
    return left + right[::-1]


def palm(size):
    """The palm's polygons: a leaning trunk that widens to its foot, leaves that rise from the crown and droop."""
    small = size <= 24
    crown = (0.535, 0.375)
    # each leaf: where it is pulled to, its tip, its half width
    leaves = [((0.36, 0.20), (0.155, 0.345), 0.052), ((0.72, 0.18), (0.880, 0.375), 0.052),
              ((0.36, 0.34), (0.235, 0.585), 0.048), ((0.72, 0.34), (0.800, 0.610), 0.048)]
    if small:
        leaves += [((0.50, 0.22), (0.500, 0.130), 0.050)]
    else:
        leaves += [((0.46, 0.20), (0.325, 0.135), 0.044), ((0.60, 0.18), (0.725, 0.130), 0.044)]
    grow = 1.35 if small else 1.15 if size <= 48 else 1.0
    out = [blade(crown, pull, tip, lambda t, w=w: grow * w * (0.35 + 0.65 * math.sin(math.pi * (t * 1.25 + 0.1))
                                                              if t < 0.32 else math.cos((t - 0.32) / 0.68 * math.pi / 2) ** 0.8))
           for pull, tip, w in leaves]
    foot = 0.048 * grow
    out.append(blade(crown, (0.56, 0.62), (0.445, 0.87), lambda t: 0.020 * grow + (foot - 0.020 * grow) * t * t))
    return out


def render_launcher(size):
    """The launcher's icon: (r, g, b, a) bytes, row by row."""
    n = 8 if size <= 64 else 4  # supersampling per side
    N = size * n
    dark = bytearray(N * N)  # the palm, filled a line at a time
    for polygon in palm(size):
        for row in range(N):
            y, crossings = (row + 0.5) / N, []
            for (x0, y0), (x1, y1) in zip(polygon, polygon[1:] + polygon[:1]):
                if (y0 <= y) != (y1 <= y):
                    crossings.append((x0 + (y - y0) / (y1 - y0) * (x1 - x0), 1 if y1 > y0 else -1))
            crossings.sort()
            turns = 0
            for (x, way), after in zip(crossings, crossings[1:]):
                turns += way
                a, b = max(0, math.ceil(x * N - 0.5)), min(N, math.ceil(after[0] * N - 0.5))
                if turns and b > a:
                    dark[row * N + a:row * N + b] = b"\1" * (b - a)
    out = bytearray()
    for py in range(size):
        for px in range(size):
            tile = ink = 0
            for sy in range(py * n, py * n + n):
                for sx in range(px * n, px * n + n):
                    x, y = (sx + 0.5) / N, (sy + 0.5) / N
                    cx, cy = min(max(x, RADIUS), 1 - RADIUS), min(max(y, RADIUS), 1 - RADIUS)
                    if (x - cx) ** 2 + (y - cy) ** 2 <= RADIUS * RADIUS:
                        tile += 1
                        ink += dark[sy * N + sx]
            colour = mix(ORANGE, BLACK, ink / tile) if tile else (0, 0, 0)
            out += bytes([int(c * 255 + 0.5) for c in colour])
            out.append(int(tile * 255 / (n * n) + 0.5))
    return bytes(out)


def png(size, rgba):
    raw = b"".join(b"\0" + rgba[y * size * 4:(y + 1) * size * 4] for y in range(size))  # each row's filter: none

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def write_header(path):
    """_NET_WM_ICON's layout: width, height, then ARGB pixels, one per `unsigned long` (Xlib's 32-bit format), for
    each size."""
    words = []
    for s in (32, 64, 128):
        rgba = render_launcher(s)
        words += [s, s]
        for i in range(0, len(rgba), 4):
            r, g, b, a = rgba[i:i + 4]
            words.append(a << 24 | r << 16 | g << 8 | b)
    lines = ["// Generated by launcher/make_icon.py --header - do not edit.", "#pragma once",
             "static const unsigned long g_launcher_icon[] = {"]
    for i in range(0, len(words), 8):
        lines.append("    " + ", ".join("0x%08x" % w for w in words[i:i + 8]) + ",")
    lines.append("};")
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    os.replace(tmp, path)


def write_icns(path):
    """Apple's icon container: 'icns', its length, then (type, length, PNG) entries."""
    entries = b""
    for kind, size in ((b"icp4", 16), (b"icp5", 32), (b"icp6", 64), (b"ic07", 128), (b"ic08", 256)):
        data = png(size, render_launcher(size))
        entries += kind + struct.pack(">I", 8 + len(data)) + data
    tmp = path + ".tmp"
    with open(tmp, "wb") as f:
        f.write(b"icns" + struct.pack(">I", 8 + len(entries)) + entries)
    os.replace(tmp, path)


def main():
    if "--icns" in sys.argv:
        write_icns(sys.argv[sys.argv.index("--icns") + 1])
        return
    if "--header" in sys.argv:
        write_header(sys.argv[sys.argv.index("--header") + 1])
        return
    here = os.path.dirname(os.path.abspath(__file__))
    sizes = [16, 20, 24, 32, 40, 48, 64, 256]
    for name, draw, out, single in (
            ("launcher", render_launcher, os.path.join(here, "launcher.ico"), os.path.join(here, "launcher.png")),
            ("game", render_game, os.path.join(here, "..", "src", "vcs.ico"), None)):
        images = [png(s, draw(s)) for s in sizes]
        if "--png" in sys.argv:
            folder = sys.argv[sys.argv.index("--png") + 1]
            os.makedirs(folder, exist_ok=True)
            for s, data in zip(sizes, images):
                with open(os.path.join(folder, "%s_%d.png" % (name, s)), "wb") as f:
                    f.write(data)
        header = struct.pack("<HHH", 0, 1, len(sizes))
        offset = 6 + 16 * len(sizes)
        entries = b""
        for s, data in zip(sizes, images):
            entries += struct.pack("<BBBBHHII", s % 256, s % 256, 0, 0, 1, 32, len(data), offset)
            offset += len(data)
        out = os.path.normpath(out)
        with open(out, "wb") as f:
            f.write(header + entries + b"".join(images))
        print("wrote " + out)
        if single:
            with open(single, "wb") as f:
                f.write(images[-1])
            print("wrote " + single)


if __name__ == "__main__":
    main()
