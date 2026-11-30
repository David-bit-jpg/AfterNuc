# Builds the seamless 64 x 64 pixel tile library (1 tile = 1 m) from code recipes and the shared palette.
#   D:\SD\venv\Scripts\python.exe -I D:\GameDev\UE5Game\Tools\pixelart\build_tiles.py [name ...] [--force]
# Each recipe draws the structure exactly (brick bond, plank seams, grout, shingle rows ...); if the local AI made a
# texture for that tile (Saved/PixelTexWork/gen/<name>_raw.png) its light/dark pattern becomes the detail inside the
# structure. Every pixel is a palette index. Tiles edited by hand (file changed since we wrote it) are never
# overwritten unless --force. Writes Art/PixelTex/tiles/<name>.png, palette.json/.gpl and preview.png (3x3 repeats).
import hashlib
import json
import os
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from px import Canvas, Palette  # noqa: E402

ROOT = r"D:\GameDev\UE5Game"
OUT = os.path.join(ROOT, "Art", "PixelTex", "tiles")
GEN = os.path.join(ROOT, "Saved", "PixelTexWork", "gen")
N = 128   # pixels per metre (one tile = 1 m)
U = N // 64   # structure sizes below are written for 64 px / m and scaled by U; 1 px details stay 1 px

PAL = Palette({
    "brick": (150, 62, 46), "mortar": (152, 148, 140), "siding": (212, 208, 196), "plaster": (198, 178, 148),
    "paint": (198, 196, 190), "woodfloor": (142, 92, 54), "tilecream": (214, 202, 178), "grout": (122, 118, 110),
    "bathwhite": (222, 226, 228), "bathblue": (124, 166, 196), "carpet": (128, 64, 56), "concrete": (140, 140, 136),
    "grass": (84, 134, 58), "dirt": (124, 92, 62), "asphalt": (68, 70, 74), "sidewalk": (170, 168, 162),
    "shingle": (80, 82, 90), "clay": (186, 96, 52), "wood": (182, 140, 92), "metal": (170, 172, 174),
    "steel": (140, 150, 162), "fabric": (190, 176, 150), "leather": (112, 72, 44), "denim": (60, 86, 132),
    "foliage": (62, 114, 48), "bark": (98, 72, 50), "plastic": (220, 218, 210), "cardboard": (168, 130, 86),
    "rubber": (46, 46, 50), "tar": (50, 50, 52), "gravel": (124, 122, 116),
    "drygrass": (112, 126, 58), "stone": (112, 104, 96), "stonedeep": (78, 76, 86), "rust": (156, 84, 42), "glow": (112, 214, 84),
    "crystal": (104, 168, 228), "flowerw": (230, 228, 210), "flowery": (226, 196, 70), "stain": (40, 38, 40), "leaf": (150, 96, 40),
})


def ai(name):
    p = os.path.join(GEN, name + "_raw.png")
    return p if os.path.exists(p) else None


def ring(field):
    return (field - field.min()) / max(1e-6, field.max() - field.min())


# ---- recipes ------------------------------------------------------------------------------------------------------
def brick(c):
    c.fill(c.pal("mortar", 2))
    d = c.detail(ai("brick"), 0.45, 6 * U)
    rh, bw = 4 * U, 16 * U                           # 6.25 cm courses, 25 cm bricks
    for row in range(N // rh):
        off = (row % 2) * (bw // 2)
        for k in range(N // bw):
            x0, y0 = k * bw + off, row * rh
            tone = c.rng.choice([0.0, 0.1, -0.12, 0.2, -0.05])
            for y in range(rh - 1):
                for x in range(bw - 1):
                    v = d[(y0 + y) % N, (x0 + x) % N] + tone
                    s = 1 + int(v * 2.6)
                    if y == 0: s += 1                    # lit top edge
                    if y == rh - 2: s -= 1               # shaded bottom edge
                    c.px(x0 + x, y0 + y, c.pal("brick", s))
        c.hline(0, row * rh + rh - 1, N, c.pal("mortar", 1))
    c.speckle("mortar", 3, 0.04, c.a == c.pal("mortar", 2))


def boards(c, name, h, gap_shade=0, grain=True, src=None, vertical_seams=0, shades=(2, 2, 2, 1, 3)):
    d = c.detail(src, 0.4, 8 * U)
    g = c.noise(8 * U, 2, sx=4.0, sy=0.5)                # long grain streaks
    for row in range(N // h):
        base_s = int(c.rng.choice(shades))
        y0 = row * h
        for y in range(h):
            for x in range(N):
                # One main shade per board (most mid, some darker or lighter) plus sparse grain pixels.
                s = base_s
                v = g[(y0 + y) % N, x] if grain else d[(y0 + y) % N, x]
                if v > 0.86: s = min(3, base_s + 1)
                elif v < 0.12: s = max(1, base_s - 1)
                if y == 0: s = 4                         # board top catches the light
                if y == h - 1: s = gap_shade             # gap / shadow line
                c.px(x, y0 + y, c.pal(name, s))
        if grain:                                     # fine dark grain lines along each board
            for _ in range(2 * U):
                gy, gx, L = y0 + int(c.rng.integers(2, h - 2)), int(c.rng.integers(0, N)), int(c.rng.integers(10, 30)) * U
                c.hline(gx, gy, L, c.pal(name, 1))
        for _ in range(vertical_seams):
            x = int(c.rng.integers(0, N))
            c.vline(x, y0 + 1, h - 2, c.pal(name, 0))


def siding(c):
    boards(c, "siding", 8 * U, 1, grain=True, src=ai("siding"), shades=(2, 2, 3))


def wood_floor(c):
    boards(c, "woodfloor", 7 * U + 2, 0, grain=True, src=ai("wood_floor"), vertical_seams=1)


def wood(c):
    d = ring(c.noise(8 * U, 3, sx=6.0, sy=0.4))
    c.shade_field(np.ones((N, N), bool), "wood", d, 1, 3)
    for _ in range(3 * U * U):                               # darker grain lines that wander
        y = c.rng.integers(0, N);
        for x in range(N):
            y += c.rng.choice([0, 0, 0, 1, -1])
            c.px(x, y, c.pal("wood", 1))
    k = c.rng.integers(0, N, 2)                      # one knot
    c.rect(k[0], k[1], 3, 2, c.pal("wood", 0)); c.px(k[0] + 1, k[1], c.pal("wood", 1))


def flat(name, lo=1, hi=3, cell=8, spk=0.03, src=None, mix=0.4):
    def r(c):
        c.shade_field(np.ones((N, N), bool), name, ring(c.detail(src, mix, cell * U)), lo, hi)
        c.speckle(name, max(0, lo - 1), spk)
        c.speckle(name, min(4, hi + 1), spk * 0.6)
    return r


def tiles(c, name, size, grout="grout", alt=None):
    d = ring(c.noise(16 * U, 2))
    for ty in range(N // size):
        for tx in range(N // size):
            nm = alt if (alt and (tx + ty) % 3 == 0) else name
            x0, y0 = tx * size, ty * size
            for y in range(size):
                for x in range(size):
                    if x == size - 1 or y == size - 1:
                        c.px(x0 + x, y0 + y, c.pal(grout, 2))
                    else:
                        s = 2 + (1 if (x == 0 or y == 0) else 0) - (1 if (x == size - 2 or y == size - 2) else 0)
                        if d[(y0 + y) % N, (x0 + x) % N] > 0.8 and s == 2: s = 1
                        c.px(x0 + x, y0 + y, c.pal(nm, s))


def tile_floor(c): tiles(c, "tilecream", 16 * U)
def bath_tile(c): tiles(c, "bathwhite", 8 * U, alt="bathblue")


def dith(c, name, s0, s1, amount, cell=None):
    """Base of shade s0 dithered toward s1 (Bayer pattern): amount 0..1, modulated by a very soft tile-scale field.
    Gives large-scale variation as a pixel pattern instead of soft blobs."""
    f = ring(c.noise(cell or N // 2, 2))
    m = np.ones((N, N), bool)
    B = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16.0
    ys, xs = np.mgrid[0:N, 0:N]
    pick = B[ys % 4, xs % 4] < amount * (0.6 + 0.8 * f)
    c.a[m & ~pick] = c.pal(name, s0)
    c.a[m & pick] = c.pal(name, s1)


def stones(c, n, name, lit, shadow, size=(1, 2)):
    for _ in range(n):
        x, y = c.rng.integers(0, N, 2); w = int(c.rng.integers(size[0], size[1] + 1))
        c.hline(x, y, w, c.pal(name, lit)); c.hline(x, y + 1, w, c.pal(shadow[0], shadow[1]))


def sidewalk(c):
    # One 1 m slab: light concrete, fine pitting, a bevelled top/left edge and a 2 px expansion joint.
    dith(c, "sidewalk", 3, 2, 0.22)
    c.speckle("sidewalk", 1, 0.02); c.speckle("sidewalk", 4, 0.025)
    stones(c, 10 * U, "sidewalk", 4, ("sidewalk", 1))
    c.hline(0, N - 2, N, c.pal("sidewalk", 1)); c.vline(N - 2, 0, N, c.pal("sidewalk", 1))
    c.hline(0, N - 1, N, c.pal("sidewalk", 0)); c.vline(N - 1, 0, N, c.pal("sidewalk", 0))
    c.hline(0, 0, N - 2, c.pal("sidewalk", 4)); c.vline(0, 0, N - 2, c.pal("sidewalk", 4))


def concrete(c):
    dith(c, "concrete", 2, 3, 0.3)
    c.speckle("concrete", 1, 0.03); c.speckle("concrete", 4, 0.015)
    x, y = c.rng.integers(0, N, 2)                   # one hairline crack with a lit lip
    for _ in range(30 * U):
        c.px(x, y, c.pal("concrete", 0)); c.px(x, y - 1, c.pal("concrete", 3))
        x += c.rng.choice([1, 1, 0]); y += c.rng.choice([1, 0, 0, -1])


def grass(c):
    # Dark soil-shadow base covered by short leaning blades; clumps vary the blade shade, never flat patches.
    c.fill(c.pal("grass", 1))
    clump = ring(c.noise(N // 4, 2))
    for _ in range(900 * U * U // 2):
        x, y = c.rng.integers(0, N, 2)
        h = int(c.rng.integers(2, 4 + U))
        lean = c.rng.choice([-1, 0, 0, 1])
        k = clump[y % N, x % N]
        body = 2 if c.rng.random() > k * 0.9 else 3
        for i in range(h):
            c.px(x + (lean if i >= h // 2 else 0), y - i, c.pal("grass", body))
        c.px(x + lean, y - h, c.pal("grass", min(4, body + (1 if c.rng.random() < 0.35 else 0))))   # lit tip
        c.px(x, y + 1, c.pal("grass", 0))                                                             # root shadow
    c.speckle("grass", 0, 0.015)


def dirt(c):
    dith(c, "dirt", 2, 1, 0.3)
    c.speckle("dirt", 3, 0.05); c.speckle("dirt", 0, 0.03)
    for _ in range(18 * U * U):                      # pebbles: lit top, shadow below
        x, y = c.rng.integers(0, N, 2)
        c.rect(x, y, 2, 2, c.pal("gravel", 3)); c.px(x, y, c.pal("gravel", 4)); c.hline(x, y + 2, 2, c.pal("dirt", 0))


def asphalt(c):
    # Fine aggregate: mid grey base, dark binder and light chips, a few bigger stones; no soft patches.
    dith(c, "asphalt", 2, 1, 0.35)
    c.speckle("asphalt", 3, 0.07); c.speckle("asphalt", 0, 0.05); c.speckle("gravel", 2, 0.015)
    stones(c, 14 * U, "asphalt", 4, ("asphalt", 0))


def tar(c):
    flat("tar", 1, 2, 3, 0.0)(c); c.speckle("gravel", 2, 0.06); c.speckle("gravel", 4, 0.02)


def shingle(c):
    d = c.detail(ai("shingle"), 0.4, 6 * U)
    rh, tw = 8 * U, 16 * U
    for row in range(N // rh):
        off = (row % 2) * (tw // 2)
        for k in range(N // tw):
            tone = c.rng.uniform(-0.2, 0.2)
            for y in range(rh):
                for x in range(tw):
                    X, Y = k * tw + off + x, row * rh + y
                    s = 1 + int((d[Y % N, X % N] + tone) * 2.4)
                    if y == rh - 1 or x == tw - 1: s = 0          # tab gaps and the shadow under each row
                    elif y == rh - 2: s = max(1, s - 1)
                    elif y == 0: s = min(4, s + 1)
                    c.px(X, Y, c.pal("shingle", s))


def clayroof(c):
    rh, tw = 8 * U, 8 * U
    for row in range(N // rh):
        off = (row % 2) * (tw // 2)
        for k in range(N // tw):
            for y in range(rh):
                for x in range(tw):
                    s = [1, 3, 4, 3, 3, 2, 2, 1][x * 8 // tw]     # round barrel: light left of centre, dark edges
                    if y == rh - 1: s = 0
                    elif y == rh - 2: s -= 1
                    c.px(k * tw + off + x, row * rh + y, c.pal("clay", s))
    c.speckle("clay", 1, 0.03)


def metal(c):
    flat("metal", 2, 3, 3, 0.0)(c)
    for _ in range(5 * U * U):                       # faint scratches
        x, y = c.rng.integers(0, N, 2); L = int(c.rng.integers(4, 10))
        c.line(x, y, x + L, y - L // 3, c.pal("metal", 4))
    c.speckle("metal", 1, 0.015)


def steel(c):
    g = ring(c.noise(8 * U, 3, sx=8.0, sy=0.15))     # brushed streaks
    c.shade_field(np.ones((N, N), bool), "steel", g, 1, 4)


def fabric(c):
    ys, xs = np.mgrid[0:N, 0:N]
    weave = ((xs // 2 + ys // 2) % 2).astype(float)
    c.shade_field(np.ones((N, N), bool), "fabric", ring(weave * 0.7 + c.noise(4, 2) * 0.3), 1, 3)


def denim(c):
    ys, xs = np.mgrid[0:N, 0:N]
    twill = (((xs + ys) // 2) % 2).astype(float)     # diagonal twill
    c.shade_field(np.ones((N, N), bool), "denim", ring(twill * 0.6 + c.noise(16, 2) * 0.4), 1, 3)
    c.speckle("denim", 4, 0.03)


def leather(c):
    flat("leather", 1, 3, 4, 0.04)(c)
    for _ in range(6 * U * U):
        x, y = c.rng.integers(0, N, 2); c.line(x, y, x + c.rng.integers(3, 8), y + c.rng.integers(-2, 3), c.pal("leather", 0))


def carpet(c):
    m = np.ones((N, N), bool)
    c.dither(m, c.pal("carpet", 2), c.pal("carpet", 1), 0.35)
    c.speckle("carpet", 3, 0.10); c.speckle("carpet", 0, 0.05)


def foliage(c):
    c.fill(c.pal("foliage", 0))
    for _ in range(140 * U * U):                     # leaf clusters: lit top-left, dark below
        x, y = c.rng.integers(0, N, 2)
        c.rect(x, y, 3, 3, c.pal("foliage", 2)); c.px(x, y, c.pal("foliage", 3)); c.px(x + 1, y, c.pal("foliage", 4))
        c.hline(x, y + 3, 3, c.pal("foliage", 1))


def bark(c):
    g = ring(c.noise(8 * U, 3, sx=0.25, sy=6.0))     # vertical ridges
    c.shade_field(np.ones((N, N), bool), "bark", g, 0, 3)


def cardboard(c):
    ys, xs = np.mgrid[0:N, 0:N]
    corr = ((xs % 6) < 2).astype(float)
    c.shade_field(np.ones((N, N), bool), "cardboard", ring(corr * 0.6 + c.noise(4, 2) * 0.4), 1, 3)


RECIPES = {
    "brick": brick, "siding": siding, "plaster": flat("plaster", 1, 3, 4, 0.05, None), "paint": flat("paint", 2, 2, 8, 0.03),
    "wood_floor": wood_floor, "tile_floor": tile_floor, "bath_tile": bath_tile, "carpet": carpet, "concrete": concrete,
    "grass": grass, "dirt": dirt, "asphalt": asphalt, "sidewalk": sidewalk, "shingle": shingle, "clayroof": clayroof,
    "wood": wood, "metal": metal, "steel": steel, "fabric": fabric, "leather": leather, "denim": denim,
    "foliage": foliage, "bark": bark, "plastic": flat("plastic", 2, 2, 4, 0.025), "cardboard": cardboard,
    "rubber": flat("rubber", 1, 2, 3, 0.04), "tar": tar,
}


# ---- variants: the base tile with something on it; the 3D town mixes them per cell so the ground never repeats ----
def blob(c, cx, cy, r, fn, rough=0.35):
    """Calls fn(x, y, edge) for pixels of a ragged wrap-around blob; edge = 1 near the rim (for dithered edges)."""
    nz = c.noise(8 * U, 2)
    for y in range(int(cy - r - 2), int(cy + r + 3)):
        for x in range(int(cx - r - 2), int(cx + r + 3)):
            d = ((x - cx) ** 2 + (y - cy) ** 2) ** 0.5 / r + (nz[y % N, x % N] - 0.5) * rough * 2
            if d < 1.0:
                fn(x, y, 1 if d > 0.78 else 0)


def crack(c, name, n=1, length=40):
    for _ in range(n):
        x, y = (int(v) for v in c.rng.integers(0, N, 2))
        for _ in range(length * U):
            c.px(x, y, c.pal(name, 0))
            if c.rng.random() < 0.08:   # little branch
                bx, by = x, y
                for _ in range(int(c.rng.integers(3, 8))):
                    bx += int(c.rng.choice([1, 0])); by += int(c.rng.choice([1, -1])); c.px(bx, by, c.pal(name, 0))
            x += int(c.rng.choice([1, 1, 0])); y += int(c.rng.choice([1, 0, 0, -1]))


def variant(base, extra):
    def r(c):
        RECIPES[base](c)
        extra(c)
    return r


def flowers(c):
    for _ in range(14 * U * U):
        x, y = c.rng.integers(0, N, 2); col = "flowerw" if c.rng.random() < 0.6 else "flowery"
        c.px(x, y, c.pal(col, 3)); c.px(x + 1, y, c.pal(col, 2)); c.px(x, y + 1, c.pal(col, 1)); c.px(x, y - 1, c.pal(col, 4))


def dry_patch(c):
    # A worn spot: some blades turn olive and a little soil shows through; mixed into the grass, ragged edge.
    cx, cy = c.rng.integers(0, N, 2)
    def f(x, y, e):
        r = c.rng.random()
        if r < (0.25 if e else 0.55):
            c.px(x, y, c.pal("drygrass", int(c.rng.integers(1, 4))))
        elif r < (0.28 if e else 0.62):
            c.px(x, y, c.pal("dirt", 2))
    blob(c, cx, cy, 16 * U, f, rough=0.6)


def leaves(c):
    for _ in range(10 * U * U):
        x, y = c.rng.integers(0, N, 2)
        c.px(x, y, c.pal("leaf", 3)); c.px(x + 1, y, c.pal("leaf", 2)); c.px(x + 1, y + 1, c.pal("leaf", 1))


def oil(c):
    cx, cy = c.rng.integers(0, N, 2)
    blob(c, cx, cy, 12 * U, lambda x, y, e: (not e or (x + y) % 2 == 0) and c.px(x, y, c.pal("stain", 1 + (x * 7 + y * 3) % 2)))


def patch(c, name):
    x0, y0 = c.rng.integers(0, N, 2); w, h = int(c.rng.integers(20, 40)) * U, int(c.rng.integers(12, 26)) * U
    for y in range(h):
        for x in range(w):
            s = 1 if c.rng.random() < 0.8 else 2
            if x == 0 or y == 0: s = 0
            c.px(x0 + x, y0 + y, c.pal(name, s))


def gum(c, name):
    for _ in range(9 * U):
        x, y = c.rng.integers(0, N, 2); c.rect(x, y, 2, 2, c.pal(name, 1)); c.px(x, y, c.pal(name, 0))


def scuffs(c, name):
    for _ in range(6 * U):
        x, y = c.rng.integers(0, N, 2); L = int(c.rng.integers(6, 16)) * U
        c.line(x, y, x + L, y + int(c.rng.integers(-3, 4)), c.pal(name, 4))


VARIANTS = {
    "grass_v1": variant("grass", flowers), "grass_v2": variant("grass", dry_patch), "grass_v3": variant("grass", leaves),
    "asphalt_v1": variant("asphalt", lambda c: crack(c, "asphalt", 2, 50)), "asphalt_v2": variant("asphalt", lambda c: patch(c, "asphalt")),
    "asphalt_v3": variant("asphalt", oil),
    "sidewalk_v1": variant("sidewalk", lambda c: crack(c, "sidewalk", 1, 45)), "sidewalk_v2": variant("sidewalk", lambda c: gum(c, "sidewalk")),
    "sidewalk_v3": variant("sidewalk", leaves),
    "dirt_v1": variant("dirt", leaves), "dirt_v2": variant("dirt", dry_patch),
    "concrete_v1": variant("concrete", oil), "concrete_v2": variant("concrete", lambda c: crack(c, "concrete", 2, 40)),
    "wood_floor_v1": variant("wood_floor", lambda c: scuffs(c, "woodfloor")),
    "tile_floor_v1": variant("tile_floor", lambda c: crack(c, "grout", 1, 30)),
    "carpet_v1": variant("carpet", lambda c: gum(c, "carpet")),
}
RECIPES.update(VARIANTS)


# ---- underground: rock types (top-down rock blocks and tunnel floors) ----
def rock_base(c, name):
    dith(c, name, 2, 1, 0.32)
    c.speckle(name, 3, 0.05); c.speckle(name, 0, 0.04)
    for _ in range(5 * U):                           # chunky stones: lit top-left, shadow bottom-right
        x, y = c.rng.integers(0, N, 2); w = int(c.rng.integers(4, 10)) * U // 2 + 2
        c.rect(x, y, w, w, c.pal(name, 2)); c.hline(x, y, w, c.pal(name, 3)); c.vline(x, y, w, c.pal(name, 3))
        c.hline(x, y + w, w + 1, c.pal(name, 0)); c.vline(x + w, y, w + 1, c.pal(name, 0))
    crack(c, name, 2, 30)


def nuggets(c, col, n, size=(2, 4)):
    for _ in range(n):
        x, y = c.rng.integers(0, N, 2); w = int(c.rng.integers(size[0], size[1] + 1))
        c.rect(x, y, w, w, c.pal(col, 2)); c.px(x, y, c.pal(col, 4)); c.px(x + 1, y, c.pal(col, 3))
        c.hline(x, y + w, w, c.pal(col, 0))


def shards(c, col, n):
    for _ in range(n):
        x, y = c.rng.integers(0, N, 2); L = int(c.rng.integers(5, 11))
        for i in range(L):
            c.px(x + i // 2, y - i, c.pal(col, 4 if i == L - 1 else 3)); c.px(x + i // 2 + 1, y - i, c.pal(col, 1))


ROCKS = {
    "rock": lambda c: rock_base(c, "stone"),
    "deeprock": lambda c: rock_base(c, "stonedeep"),
    "ore": lambda c: (rock_base(c, "stone"), nuggets(c, "rust", 22 * U), nuggets(c, "metal", 8 * U)),
    "radrock": lambda c: (rock_base(c, "stonedeep"), nuggets(c, "glow", 18 * U, (1, 3))),
    "crystal": lambda c: (rock_base(c, "stonedeep"), shards(c, "crystal", 16 * U)),
}
RECIPES.update(ROCKS)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    force = "--force" in sys.argv
    os.makedirs(OUT, exist_ok=True)
    PAL.save(os.path.join(ROOT, "Art", "PixelTex"))
    man_p = os.path.join(OUT, ".written.json")
    man = json.load(open(man_p)) if os.path.exists(man_p) else {}
    built = []
    for name in args or list(RECIPES):
        dst = os.path.join(OUT, name + ".png")
        if os.path.exists(dst) and not force:
            h = hashlib.md5(open(dst, "rb").read()).hexdigest()
            if man.get(name) != h:
                print("skip (edited by hand):", name)
                continue
        c = Canvas(PAL, N, N, seed=sum(map(ord, name)))
        RECIPES[name](c)
        c.save(dst)
        man[name] = hashlib.md5(open(dst, "rb").read()).hexdigest()
        built.append(name)
    json.dump(man, open(man_p, "w"), indent=1)
    # Preview: every tile repeated 3 x 3 (seams show up here), 2x zoom, labelled grid.
    names = list(RECIPES)
    cols = 6
    sheet = Image.new("RGB", (cols * 3 * N * 2, ((len(names) + cols - 1) // cols) * 3 * N * 2), (30, 30, 30))
    for i, n in enumerate(names):
        p = os.path.join(OUT, n + ".png")
        if not os.path.exists(p):
            continue
        t = Image.open(p).convert("RGB")
        rep = Image.new("RGB", (3 * N, 3 * N))
        for yy in range(3):
            for xx in range(3):
                rep.paste(t, (xx * N, yy * N))
        sheet.paste(rep.resize((6 * N, 6 * N), Image.NEAREST), ((i % cols) * 6 * N, (i // cols) * 6 * N))
    sheet.save(os.path.join(ROOT, "Art", "PixelTex", "preview.png"))
    print("built", len(built), "tiles:", " ".join(built))


if __name__ == "__main__":
    main()
