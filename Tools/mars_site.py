# The land round the start (Coprates): a flat valley shut in by mountains, 32.8 km square at 16 m, and what can be seen beyond it,
# 131 km square at 128 m. Carved by running water, slides and wind. Heights in metres, floor at 0.
# Run: /d/SD/venv/Scripts/python.exe Tools/mars_site.py   ->  Data/mars_site.bin, Data/mars_far.bin, Art/Mars/*.png
import os, numpy as np
from scipy import ndimage as nd
from PIL import Image
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART = os.path.join(ROOT, "Art", "Mars")
os.makedirs(ART, exist_ok=True)
rng = np.random.default_rng(7)
TAB = rng.random((256, 256)).astype(np.float32)


def noise(x, y, seed=0):
    x = x + seed * 17.31; y = y - seed * 9.77
    xi, yi = np.floor(x).astype(np.int64), np.floor(y).astype(np.int64)
    u, v = (x - xi).astype(np.float32), (y - yi).astype(np.float32)
    u, v = u * u * u * (u * (u * 6 - 15) + 10), v * v * v * (v * (v * 6 - 15) + 10)
    g = lambda a, b: TAB[b & 255, a & 255]
    return (g(xi, yi) * (1 - u) + g(xi + 1, yi) * u) * (1 - v) + (g(xi, yi + 1) * (1 - u) + g(xi + 1, yi + 1) * u) * v


def fbm(x, y, o=5, seed=0, ridged=False, gain=0.5):
    s, a, t = 0, 1.0, 0.0
    for k in range(o):
        n = noise(x, y, seed + k * 3)
        n = 1 - np.abs(2 * n - 1) if ridged else 2 * n - 1
        s = s + a * n; t += a; a *= gain
        x, y = x * 1.97 * 0.8 - y * 1.97 * 0.6 + 5.1, x * 1.97 * 0.6 + y * 1.97 * 0.8 - 3.7
    return s / t


step = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1))


def base(x, y):
    """Kilometres in, metres out."""
    wx = x + 1.5 * fbm(x / 5, y / 5, 4, 1) + 0.30 * fbm(x / 1.1, y / 1.1, 3, 11)
    wy = y + 1.3 * fbm(x / 5, y / 5, 4, 5) + 0.30 * fbm(x / 1.1, y / 1.1, 3, 15)
    # the great trough runs east and west; ours is one closed basin of it
    e = (np.abs(wx / 8.2) ** 2.6 + np.abs(wy / 4.1) ** 2.6) ** (1 / 2.6)
    d = (e - 1) * 4.1                                              # km outside the floor
    wall = 420 * step(0, 0.9, d) + 2500 * step(0.35, 4.2, d) + 900 * step(3.5, 8.5, d)
    peaks = fbm(x / 3.4, y / 3.4, 6, 21, True, 0.52)
    h = wall + step(0.6, 4.5, d) * (peaks - 0.55) * 2300
    # beyond: the trough goes on, other mountains, at last the high plain
    far = step(9, 22, np.hypot(x, y * 1.15))
    tr = np.abs(y + 5 * fbm(x / 19, y / 40, 3, 31)) / 24
    plain = 900 + 3400 * step(0.45, 1.15, tr) + 420 * fbm(x / 9, y / 9, 5, 35) * (1 - step(1.0, 1.3, tr)) + 130 * fbm(x / 6, y / 6, 5, 37)
    mesa = step(0.52, 0.6, fbm(x / 11, y / 11, 4, 41) * 0.5 + 0.5) * 1500 * (1 - step(0.75, 1.05, tr))
    h = h * (1 - far) + far * (plain + mesa + (fbm(x / 7, y / 7, 5, 43, True) - 0.5) * 1100 * (1 - step(0.9, 1.2, tr)))
    # one gap in the ring, to the west-south-west
    gap = np.exp(-((wy + 0.8 + 0.12 * (wx + 9)) / 0.55) ** 2) * step(6.0, 8.5, -wx) * (1 - step(15, 22, -wx))
    h = h * (1 - 0.93 * gap) + 0.93 * gap * (40 + 520 * step(7, 12, -wx))
    return h.astype(np.float32)


def streams(h, cell, n, k, m=0.45):
    """Water finds the steepest way down, gathers, and cuts where much of it runs steeply."""
    H, Wd = h.shape
    idx = np.arange(H * Wd).reshape(H, Wd)
    off = [(dy, dx) for dy in (-1, 0, 1) for dx in (-1, 0, 1) if dy or dx]
    for it in range(n):
        # which way it runs is never quite the same twice: without this every slope is combed straight down the grid
        q0 = h + nd.gaussian_filter(rng.standard_normal(h.shape).astype(np.float32), 1.6) * cell * 1.1
        p = np.pad(q0, 1, constant_values=1e9)
        best, rec = np.zeros_like(h), idx.copy()
        for dy, dx in off:
            s = (q0 - p[1 + dy:H + 1 + dy, 1 + dx:Wd + 1 + dx]) / (cell * np.hypot(dy, dx))
            q = s > best
            best[q] = s[q]
            rec[q] = (idx + dy * Wd + dx)[q]
        order = np.argsort(q0.ravel())[::-1].tolist()
        r, A = rec.ravel().tolist(), [1.0] * (H * Wd)
        for i in order:
            j = r[i]
            if j != i:
                A[j] += A[i]
        A = np.array(A, np.float32).reshape(H, Wd)
        cut = np.minimum(k * np.maximum(A - 5, 0) ** m * best, 0.35 * best * cell)
        h = h - nd.gaussian_filter(cut, 0.8)
        h = h + 0.06 * nd.laplace(h)          # and everything creeps
        if it % 6 == 5:                # slides: nothing loose stands steeper than it can
            h = slide(h, cell, 1.15, 2)
    return h, A


def slide(h, cell, tan, n):
    for _ in range(n):
        for ax in (0, 1):
            d = np.diff(h, axis=ax)
            over = np.sign(d) * np.maximum(np.abs(d) - tan * cell, 0) * 0.22
            a = np.zeros_like(h)
            sl = [slice(None)] * 2; sh = [slice(None)] * 2
            sl[ax] = slice(0, -1); sh[ax] = slice(1, None)
            a[tuple(sl)] += over; a[tuple(sh)] -= over
            h = h + a
    return h


def grid(n, span):
    a = np.linspace(-span / 2, span / 2, n, dtype=np.float32)
    return np.meshgrid(a, a)


def up(h, n):
    z = (n - 1) / (h.shape[0] - 1)
    c = np.linspace(0, h.shape[0] - 1, n)
    yy, xx = np.meshgrid(c, c, indexing="ij")
    return nd.map_coordinates(h, [yy, xx], order=3, mode="nearest").astype(np.float32)


CR = [(rng.uniform(-64, 64), rng.uniform(-64, 64), 0.9 * rng.random() ** -0.55) for _ in range(420)]


def craters(h, x, y, lo, hi, keep=0.0):
    for cx, cy, R_ in CR:
        if not lo <= R_ <= hi or np.hypot(cx, cy) < keep + R_ * 1.8:
            continue
        m = (np.abs(x - cx) < R_ * 2.4) & (np.abs(y - cy) < R_ * 2.4)
        if not m.any():
            continue
        q = np.hypot(x[m] - cx, y[m] - cy) / R_
        q = q * (1 + 0.10 * fbm(x[m] / (R_ * 0.7), y[m] / (R_ * 0.7), 3, 99))
        D = 190 * R_ ** 0.75
        z = np.where(q < 1, np.maximum((q ** 2 - 1) * D, -0.78 * D) + D * 0.22, D * 0.22 * np.maximum(q, 1) ** -3.2 * (1 - step(1.7, 2.3, q)))
        if R_ > 3.5:
            z = z + D * 0.5 * np.exp(-(q / 0.16) ** 2)
        h[m] = h[m] * (1 - 0.65 * (1 - step(0.7, 1.15, q))) + 0.65 * (1 - step(0.7, 1.15, q)) * np.median(h[m]) + z
    return h


# ---- the far country
X, Y = grid(513, 131.072)
F = base(X, Y)
F = craters(F, X, Y, 1.6, 12, 17)
F, _ = streams(F, 256, 26, 1.1)
F = up(F, 1025)
X, Y = grid(1025, 131.072)
g = np.hypot(*np.gradient(F, 128))
F = craters(F, X, Y, 0.9, 1.6, 17)
F = F + step(0.15, 0.7, g) * fbm(X / 1.3, Y / 1.3, 4, 51, True) * 190 + fbm(X / 2, Y / 2, 4, 53) * 22
print("far", F.min(), F.max())
# ---- the near country
SP = 32.768
X, Y = grid(513, SP)
S = base(X, Y)
S, _ = streams(S, 64, 44, 0.85)
S = up(S, 1025)
X, Y = grid(1025, SP)
S = S + step(0.2, 0.8, np.hypot(*np.gradient(S, 32))) * (fbm(X / 0.5, Y / 0.5, 4, 61, True) - 0.4) * 120
S, A = streams(S, 32, 18, 0.5)
S = up(S, 2049); A = up(A, 2049)
X, Y = grid(2049, SP)
g = np.hypot(*np.gradient(nd.gaussian_filter(S, 2), 16))
cliff = step(0.35, 0.95, g)
# beds of rock, hard and soft by turns: ledges on every wall, level all the way round
lv = S + 60 * fbm(X / 4, Y / 4, 3, 71)
for per, amp in ((210.0, 0.60), (74.0, 0.45)):
    t = lv / per
    f = t - np.floor(t)
    S = S + cliff * amp * per * (step(0.30, 0.78, f) - f) * (0.35 + 0.65 * TAB[0, (np.floor(t).astype(int) * 37) & 255])
S = S + cliff * (fbm(X / 0.16, Y / 0.16, 4, 73, True) - 0.45) * 34
# aprons of fallen stuff at the foot of every wall
S = np.maximum(S, nd.gaussian_filter(nd.minimum_filter(S, 9), 14) * 0.96)
S = slide(S, 16, 2.4, 2)
S = S + step(0.12, 0.45, g) * (fbm(X / 0.42, Y / 0.42, 6, 75, True, 0.55) - 0.5) * 46
# dust and sand on what is flat; dunes where the wind is funnelled
g = np.hypot(*np.gradient(nd.gaussian_filter(S, 1.5), 16))
flat = 1 - step(0.06, 0.22, g)
wind = X * 0.93 + Y * 0.36 + 0.35 * fbm(X / 1.6, Y / 1.6, 3, 81)
saw = wind / 0.19 - np.floor(wind / 0.19)
dune = np.where(saw < 0.76, saw / 0.76, (1 - saw) / 0.24)
field = step(0.02, 0.30, fbm(X / 2.6, Y / 2.6, 3, 83)) * flat * (1 - step(0.5, 3.4, S / 120))
r0 = np.hypot(X, Y)
field = field * step(0.42, 1.1, r0)
S = S + nd.gaussian_filter(dune * field, 1.0) * 13 + flat * fbm(X / 0.3, Y / 0.3, 4, 85) * 2.2
# the place itself: gently rolling, floor near nought
near = 1 - step(0.25, 1.2, r0)
S0 = nd.gaussian_filter(S, 24)[1024, 1024]
S = S - S0
F = F - S0
S = S * (1 - near) + near * (nd.gaussian_filter(S, 20) * 0.35 + fbm(X / 0.22, Y / 0.22, 4, 91) * 3.2)
# and at its edges it is the far country
B = up(F[384:641, 384:641], 2049)
e = np.maximum(np.abs(X), np.abs(Y))
k = step(SP / 2 - 2.6, SP / 2 - 0.1, e)
S = S * (1 - k) + B * k
F[385:640, 385:640] = S[8:-8:8, 8:-8:8]
print("site", S.min(), S.max(), "floor", S[1024, 1024], "start slope", np.hypot(*np.gradient(S, 16))[1014:1034, 1014:1034].max())
S.astype("<f4").tofile(os.path.join(ROOT, "Data", "mars_site.bin"))
F.astype("<f4").tofile(os.path.join(ROOT, "Data", "mars_far.bin"))


def maps(h, cell, A, name):
    g = np.hypot(*np.gradient(h, cell))
    ao = np.zeros_like(h)
    for s, w in ((2, 0.35), (6, 0.3), (18, 0.2), (50, 0.15)):
        ao += w * np.clip((nd.gaussian_filter(h, s) - h) / (cell * s * 0.5), -1, 1)
    rock = step(0.42, 0.80, g + 0.12 * fbm(X / 0.3, Y / 0.3, 3, 95)[:h.shape[0], :h.shape[1]])
    flow = np.clip(np.log1p(np.maximum(A, 0)) / 9, 0, 1) if A is not None else np.zeros_like(h)
    im = np.stack([rock, flow, np.clip(0.5 + 0.5 * ao, 0, 1)], -1)
    Image.fromarray((im * 255).astype(np.uint8)).save(os.path.join(ART, name))


maps(S, 16, A, "mars_site_mask.png")
X, Y = grid(1025, 131.072)
maps(F, 128, None, "mars_far_mask.png")


def shade(h, cell, n):
    gy, gx = np.gradient(h, cell)
    l = np.array([-0.55, -0.35, 0.6]); l /= np.linalg.norm(l)
    s = np.clip((-gx * l[0] - gy * l[1] + l[2]) / np.sqrt(1 + gx ** 2 + gy ** 2), 0, 1)
    Image.fromarray((s * 255).astype(np.uint8)).resize((1200, 1200)).save(n)


shade(S, 16, os.path.join(ART, "preview_site.png"))
shade(F, 128, os.path.join(ART, "preview_far.png"))
