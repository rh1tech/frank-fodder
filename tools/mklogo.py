#!/usr/bin/env python3
"""The logo (src/ui/fonts/logo_pixels.h): FRANK, CANNON and FODDER in wide thin
capitals between rules, and a poppy, all drawn here after the forms of the
game's title.

A pixel is 0 clear, or 1 + 32 * ramp + tone (ramp 0 cream, 1 the petals' red,
2 the stalk's green; tone 0..31 dark to light). src/ui/fodderlogo.c colours
them.

    python3 tools/mklogo.py [preview.png]        (numpy, scipy, Pillow)

Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
SPDX-License-Identifier: GPL-3.0-or-later
"""
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

SS = 6
HERE = os.path.dirname(os.path.abspath(__file__))


def arc(cx, cy, rx, ry, a0, a1, n=60):
    return [(cx + rx * math.cos(math.radians(a0 + (a1 - a0) * i / n)), cy + ry * math.sin(math.radians(a0 + (a1 - a0) * i / n)))
            for i in range(n + 1)]


# strokes in a letter 1.7 wide, 1 high (y down)
def glyph(c):
    if c == "C": return [arc(0.85, 0.5, 0.85, 0.5, -42, -318)], 1.62
    if c == "O": return [arc(0.88, 0.5, 0.88, 0.5, 0, 360)], 1.76
    if c == "A": return [[(0, 1), (0.8, 0), (1.6, 1)], [(0.34, 0.68), (1.26, 0.68)]], 1.6
    if c == "N": return [[(0, 1), (0, 0), (1.5, 1), (1.5, 0)]], 1.5
    if c == "F": return [[(0, 1), (0, 0), (1.25, 0)], [(0, 0.5), (1.1, 0.5)]], 1.25
    if c == "E": return [[(1.3, 0), (0, 0), (0, 1), (1.3, 1)], [(0, 0.49), (1.18, 0.49)]], 1.3
    if c == "D": return [[(0, 0)] + arc(0.8, 0.5, 0.85, 0.5, -90, 90) + [(0, 1), (0, 0)]], 1.65
    if c == "R": return [[(0, 1), (0, 0)] + arc(1.05, 0.285, 0.4, 0.285, -90, 90) + [(0, 0.57)], [(0.8, 0.57), (1.45, 1)]], 1.45
    if c == "K": return [[(0, 0), (0, 1)], [(1.4, 0), (0.12, 0.62)], [(0.56, 0.42), (1.48, 1)]], 1.48
    raise KeyError(c)


def word(s, h, pen, gap, rules=0, margin=0, rpen=2):
    """h high, `pen` thick, `gap` between letters; two rules `rules` away, `margin` past the ends"""
    ws = [glyph(c)[1] * h for c in s]
    W = int(sum(ws) + gap * (len(s) - 1) + 2 * margin + pen + 2)
    top = rules + rpen if rules else 0
    H = int(h + 2 * top + pen + 1)
    im = Image.new("L", (W * SS, H * SS))
    d = ImageDraw.Draw(im)
    x = margin + pen / 2 + 0.5
    for c, w in zip(s, ws):
        for st in glyph(c)[0]:
            p = [((x + a * h) * SS, (top + pen / 2 + b * h) * SS) for a, b in st]
            d.line(p, fill=255, width=round(pen * SS), joint="curve")
            r = pen * SS / 2
            for q in (p[0], p[-1]):
                d.rectangle([q[0] - r, q[1] - r, q[0] + r, q[1] + r], fill=255)
        x += w + gap
    if rules:
        d.rectangle([0, 0, W * SS, rpen * SS - 1], fill=255)
        d.rectangle([0, (H - rpen) * SS, W * SS, H * SS], fill=255)
    a = np.array(im, float).reshape(H, SS, W, SS).mean(axis=(1, 3)) / 255
    t = np.round(a * 31).astype(int)
    return np.where(t > 1, 1 + t, 0)


def noise(shape, sx, sy, rng):
    n = ndimage.gaussian_filter(rng.standard_normal(shape), (sy, sx), mode="wrap")
    return n / (n.std() + 1e-9)


def poppy(size, stalk):
    """a flower `size` across on a stalk `stalk` long"""
    k = 3
    W, H = int(size * 1.02) * k, int((size * 0.92 + stalk)) * k
    R = size * k / 2
    rng = np.random.default_rng(11)
    cx, cy = W / 2, size * 0.46 * k
    y, x = np.mgrid[0:H, 0:W].astype(float)
    val = np.zeros((H, W))
    ramp = np.zeros((H, W), int)
    # the stalk, bent a little, with hairs, and two blades of grass
    if stalk:
        for x0, bend, y0, y1, w, lum in ((0, 0.05, cy + R * 0.7, H, 0.024, 0.75), (-0.13, -0.12, H - stalk * k * 0.33, H, 0.012, 0.36),
                                         (0.11, 0.14, H - stalk * k * 0.42, H, 0.012, 0.42)):
            t = np.clip((y - y0) / (y1 - y0), 0, 1)
            mid = cx + x0 * R + bend * R * np.sin(t * 2.6 + (0.5 if x0 == 0 else 1.2)) * (1 if x0 == 0 else 1 - t)
            hw = w * R * (0.75 + 0.5 * t if x0 == 0 else 0.3 + 0.9 * t)
            jag = 1 + 0.16 * np.sin(y * 0.9) * (np.sin(y * 0.23) > 0.3)
            m = (np.abs(x - mid) < hw * jag) & (y >= y0)
            v = lum * (0.95 - 0.55 * (x - mid) / hw) * (0.55 + 0.45 * np.clip(t * 6, 0, 1))
            val = np.where(m, np.clip(v, 0.05, 1), val)
            ramp = np.where(m, 2, ramp)
    # petals from the back to the front: angle (0 right, 90 down), its reach, half its spread, how far out its middle is
    petals = [(-118, 1.00, 50, .12), (-52, 1.02, 48, .10), (22, 1.02, 44, .10), (158, 1.0, 44, .08), (92, 0.98, 66, .0),
              (-88, .60, 58, .06), (-160, .80, 50, .06), (-14, .76, 56, .05), (128, .70, 46, .05), (52, .72, 48, .05)]
    for i, (ang, reach, spread, tint) in enumerate(petals):
        a = np.radians(ang)
        dx, dy = (x - cx) / R, (y - cy) / (R * 0.93)
        r = np.hypot(dx, dy) + 1e-6
        th = np.degrees(np.arctan2(dy, dx) - a)
        th = (th + 180) % 360 - 180
        u = th / spread
        ph = rng.uniform(0, 6.28, 5)
        wob = 0.026 * np.sin(u * 5 + ph[0]) + 0.018 * np.sin(u * 9 + ph[1]) + 0.012 * np.sin(u * 17 + ph[2])
        edge = reach * (np.clip(1 - np.abs(u) ** 3.2, 0, 1) ** 0.42) + wob
        m = (np.abs(u) < 1) & (r < edge)
        if not m.any():
            continue
        far = ndimage.distance_transform_edt(m) / R                 # from its own edge
        # folds run out from the middle: noise over the angle, little of it along the way
        n1 = noise((64, 720), 7, 9, rng)
        n2 = noise((64, 720), 2.4, 14, rng)
        ti, ri = ((th + 180) * 2).astype(int) % 720, np.clip(r * 50, 0, 63).astype(int)
        fold = 0.6 * n1[ri, ti] + 0.4 * n2[ri, ti]
        s = r / reach
        v = 0.29 + 0.30 * np.clip(s, 0, 1) ** 1.3 + tint
        v += 0.060 * fold * np.clip(s * 1.6, 0, 1)
        v += 0.10 * np.sin(np.clip(u, -1, 1) * 3.0 + ph[3]) * np.clip(s, 0, 1)
        v += 0.22 * np.exp(-far / 0.018) * (0.7 + 0.3 * np.cos(np.radians(ang) + 2.3))      # the lit rim
        v += 0.10 * (-(dx * 0.5 + dy * 0.7))                                                    # light from the top left
        v -= 0.26 * np.exp(-(1 - np.abs(u)) / 0.10) * (s < 0.9)
        # its shadow on those behind
        sh = ndimage.gaussian_filter(m.astype(float), R * 0.045)
        sh = np.roll(np.roll(sh, int(R * 0.03), 0), int(R * 0.015), 1)
        val = np.where((ramp == 1), val * (1 - 0.72 * sh), val)
        val = np.where(m, np.clip(v, 0.06, 1), val)
        ramp = np.where(m, 1, ramp)
    # the heart: black, the dark of it going out in dots
    d = np.hypot((x - cx) / R, (y - cy) / (R * 0.93))
    dots = ndimage.gaussian_filter(rng.random((H, W)), k * 0.55)
    dots = (dots - dots.min()) / (dots.max() - dots.min())
    dark = np.clip((0.36 - d) / 0.17, 0, 1)
    val = np.where((ramp == 1) & (dots < 0.25 + dark * 0.62) & (d < 0.40) & (dark > 0), val * 0.12, val)
    val = np.where((ramp == 1) & (d < 0.17), 0.02 + 0.13 * np.clip(1 - np.hypot((x - cx) / R + 0.05, (y - cy) / R + 0.05) / 0.11, 0, 1), val)
    # down to size
    H2, W2 = H // k, W // k
    ramp, val = ramp[:H2 * k, :W2 * k], val[:H2 * k, :W2 * k]
    box = lambda a: a.reshape(H2, k, W2, k).mean(axis=(1, 3))
    red, green = box((ramp == 1).astype(float)), box((ramp == 2).astype(float))
    v = box(val)                                                    # clear counts as black: the edge is smooth
    q = np.clip(np.round(v * 31), 0, 31).astype(int)
    return np.where(red + green < 0.12, 0, np.where(red >= green, 1 + 32 + q, 1 + 64 + q))


def main():
    out = ["/* Made by tools/mklogo.py: 0 clear, 1 + 32 * ramp + tone */",
           "/* SPDX-License-Identifier: GPL-3.0-or-later */", "#pragma once", "#include <stdint.h>", ""]
    pics = [("cannon_big", word("CANNON", 24, 3.4, 37, 11, 38)), ("fodder_big", word("FODDER", 24, 3.4, 40.6, 11, 34)),
            ("frank_big", word("FRANK", 14, 2.3, 17)), ("poppy_big", poppy(188, 66)),
            ("poppy_small", poppy(38, 0)), ("frank_small", word("FRANK", 11, 1.9, 7)),
            ("cannon_small", word("CANNON", 11, 1.9, 7)), ("fodder_small", word("FODDER", 11, 1.9, 7))]
    for name, a in pics:
        h, w = a.shape
        data = a.ravel()
        print(name, w, h)
        out += [f"#define {name.upper()}_W {w}", f"#define {name.upper()}_H {h}", f"static const uint8_t {name}_px[{len(data)}] = {{"]
        out += ["    " + ", ".join(str(v) for v in data[i:i + 28]) + "," for i in range(0, len(data), 28)]
        out += ["};", ""]
    with open(os.path.join(HERE, "../src/ui/fonts/logo_pixels.h"), "w") as f:
        f.write("\n".join(out))


if __name__ == "__main__":
    main()
