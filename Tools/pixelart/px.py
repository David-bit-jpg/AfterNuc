# Small pixel-art library: one shared palette of named colour ramps, and a wrap-around canvas that stores palette
# indices. Everything drawn wraps at the edges, so every tile is seamless. Saved as an indexed PNG (Aseprite keeps
# the palette), so a tile can be repainted by hand and recoloured by editing the palette.
import colorsys
import json
import math
import os

import numpy as np
from PIL import Image

SHADES = 5   # every ramp: 0 = darkest .. 4 = lightest


def ramp(base, n=SHADES, spread=0.62, hue_shift=0.045, sat_shift=0.10):
    """Hue-shifted ramp around a base colour (shade 2): darker shades lean blue/purple and gain saturation, lighter
    shades lean warm/yellow and lose saturation, the usual pixel-art way of shading."""
    h, l, s = colorsys.rgb_to_hls(*[c / 255.0 for c in base])
    out = []
    for i in range(n):
        t = (i - (n - 1) / 2) / ((n - 1) / 2)            # -1 .. 1
        hh = h - hue_shift * t if (h < 0.5 or h > 0.9) else h + hue_shift * t * 0.6   # warm hues go cooler in shadow
        if t < 0:                                        # shadows drift toward blue-violet, the short way round
            d = ((0.72 - h + 0.5) % 1.0) - 0.5           # orange goes via red, green via teal (never through yellow)
            hh = (h + d * 0.12 * -t) % 1.0
        ll = min(0.97, max(0.03, l + t * spread * (0.5 if t > 0 else 0.55) * (1 - abs(l - 0.5))))
        ss = min(1.0, max(0.0, s + (-t) * sat_shift))
        out.append(tuple(int(round(c * 255)) for c in colorsys.hls_to_rgb(hh % 1.0, ll, ss)))
    return out


class Palette:
    """Named ramps -> one global indexed palette (index 0 = transparent)."""

    def __init__(self, ramps):
        self.names = list(ramps)
        self.colors = [(0, 0, 0)]
        self.base = {}
        for n in self.names:
            self.base[n] = len(self.colors)
            self.colors += ramps[n] if isinstance(ramps[n][0], (tuple, list)) else ramp(ramps[n])
        assert len(self.colors) <= 256, "palette over 256 colours"

    def __call__(self, name, shade):
        return self.base[name] + int(max(0, min(SHADES - 1, shade)))

    def pil(self):
        flat = []
        for c in self.colors:
            flat += list(c)
        return flat + [0] * (768 - len(flat))

    def save(self, folder):
        json.dump({n: [list(c) for c in self.colors[self.base[n]:self.base[n] + SHADES]] for n in self.names},
                  open(os.path.join(folder, "palette.json"), "w"), indent=1)
        with open(os.path.join(folder, "palette.gpl"), "w") as f:   # GIMP / Aseprite palette
            f.write("GIMP Palette\nName: PixelTown\nColumns: 5\n#\n")
            for n in self.names:
                for i, c in enumerate(self.colors[self.base[n]:self.base[n] + SHADES]):
                    f.write(f"{c[0]:3d} {c[1]:3d} {c[2]:3d}\t{n}_{i}\n")


class Canvas:
    def __init__(self, pal, w=64, h=64, seed=0):
        self.pal, self.w, self.h = pal, w, h
        self.a = np.zeros((h, w), np.uint8)
        self.rng = np.random.default_rng(seed)

    # ---- primitives (all wrap) -----------------------------------------------------------------------------
    def px(self, x, y, c):
        self.a[int(y) % self.h, int(x) % self.w] = c

    def rect(self, x, y, w, h, c):
        for yy in range(int(y), int(y + h)):
            for xx in range(int(x), int(x + w)):
                self.px(xx, yy, c)

    def hline(self, x, y, w, c):
        self.rect(x, y, w, 1, c)

    def vline(self, x, y, h, c):
        self.rect(x, y, 1, h, c)

    def line(self, x0, y0, x1, y1, c):
        n = int(max(abs(x1 - x0), abs(y1 - y0))) + 1
        for i in range(n):
            t = i / max(1, n - 1)
            self.px(round(x0 + (x1 - x0) * t), round(y0 + (y1 - y0) * t), c)

    def fill(self, c):
        self.a[:] = c

    # ---- tileable noise --------------------------------------------------------------------------------------
    def noise(self, cell=8, octaves=2, sx=1.0, sy=1.0):
        """Periodic value noise in 0..1 (period = canvas size). sx/sy stretch it (grain, streaks)."""
        out = np.zeros((self.h, self.w))
        amp, tot = 1.0, 0.0
        for o in range(octaves):
            cw = max(1, int(cell * sx / 2 ** o)); ch = max(1, int(cell * sy / 2 ** o))
            gx, gy = max(1, self.w // cw), max(1, self.h // ch)
            g = self.rng.random((gy, gx))
            ys, xs = np.mgrid[0:self.h, 0:self.w]
            fx, fy = xs / self.w * gx, ys / self.h * gy
            x0, y0 = np.floor(fx).astype(int), np.floor(fy).astype(int)
            tx, ty = fx - x0, fy - y0
            tx, ty = tx * tx * (3 - 2 * tx), ty * ty * (3 - 2 * ty)
            a = g[y0 % gy, x0 % gx]; b = g[y0 % gy, (x0 + 1) % gx]
            c = g[(y0 + 1) % gy, x0 % gx]; d = g[(y0 + 1) % gy, (x0 + 1) % gx]
            out += amp * ((a * (1 - tx) + b * tx) * (1 - ty) + (c * (1 - tx) + d * tx) * ty)
            tot += amp
            amp *= 0.5
        return out / tot

    def detail(self, src, mix=0.5, cell=8):
        """Detail field 0..1: AI texture luminance (if given) blended with tileable noise."""
        n = self.noise(cell, 3)
        if src is None:
            return n
        img = np.asarray(Image.open(src).convert("L").resize((self.w, self.h), Image.BOX), np.float64) / 255.0
        img = (img - img.min()) / max(1e-6, img.max() - img.min())
        return img * mix + n * (1 - mix)

    def shade_field(self, mask, name, field, lo=1, hi=3, bias=0.0):
        """Paint pixels where mask is True with shades lo..hi of a ramp, picked from a 0..1 field."""
        s = np.clip(np.round(lo + (field + bias) * (hi - lo + 0.999) - 0.5), lo, hi).astype(int)
        idx = self.pal.base[name] + s
        self.a[mask] = idx[mask]

    def speckle(self, name, shade, density, mask=None):
        m = self.rng.random((self.h, self.w)) < density
        if mask is not None:
            m &= mask
        self.a[m] = self.pal(name, shade)

    def dither(self, mask, c0, c1, level=0.5):
        """Ordered (Bayer 4x4) dither between two colours."""
        B = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16.0
        ys, xs = np.mgrid[0:self.h, 0:self.w]
        pick = B[ys % 4, xs % 4] < level
        self.a[mask & pick] = c1
        self.a[mask & ~pick] = c0

    # ---- output ---------------------------------------------------------------------------------------------
    def image(self):
        im = Image.fromarray(self.a, "P")
        im.putpalette(self.pal.pil())
        return im

    def save(self, path):
        self.image().save(path, transparency=0)
