# The planet as seen from space: 8192 x 4096 colour and normal, every named feature in its true place and size (design/gdd/gazetteer.json).
import json, os, numpy as np
from scipy import ndimage as nd
from PIL import Image
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART = os.path.join(ROOT, "Art", "Mars")
W, H = 8192, 4096
R = 3389.5
G = json.load(open(os.path.join(ROOT, "design", "gdd", "gazetteer.json"), encoding="utf-8"))
la = (0.5 - (np.arange(H, dtype=np.float32) + 0.5) / H) * np.pi
lo = ((np.arange(W, dtype=np.float32) + 0.5) / W - 0.5) * 2 * np.pi
rng = np.random.default_rng(3)
T3 = rng.random((64, 64, 64)).astype(np.float32)


def n3(x, y, z):
    xi, yi, zi = (np.floor(a).astype(np.int32) for a in (x, y, z))
    u, v, w = x - xi, y - yi, z - zi
    u, v, w = u * u * (3 - 2 * u), v * v * (3 - 2 * v), w * w * (3 - 2 * w)
    g = lambda a, b, c: T3[a & 63, b & 63, c & 63]
    return ((g(xi, yi, zi) * (1 - u) + g(xi + 1, yi, zi) * u) * (1 - v) + (g(xi, yi + 1, zi) * (1 - u) + g(xi + 1, yi + 1, zi) * u) * v) * (1 - w) + ((g(xi, yi, zi + 1) * (1 - u) + g(xi + 1, yi, zi + 1) * u) * (1 - v) + (g(xi, yi + 1, zi + 1) * (1 - u) + g(xi + 1, yi + 1, zi + 1) * u) * v) * w


def fbm(f, o, seed=0.0):
    out = np.zeros((H, W), np.float32)
    for y0 in range(0, H, 256):
        c = np.cos(la[y0:y0 + 256])[:, None]
        X, Y, Z = c * np.cos(lo)[None] + 3 + seed, c * np.sin(lo)[None] + 5 - seed, np.broadcast_to(np.sin(la[y0:y0 + 256])[:, None], (min(256, H - y0), W)) + 7
        a, k, s = 0.5, f, 0
        for _ in range(o):
            s = s + a * (n3(X * k, Y * k, Z * k) * 2 - 1); a *= 0.5; k *= 2.03
        out[y0:y0 + 256] = s
    return out


step = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1))
big = fbm(2.2, 6); mid = fbm(9, 6, 1.7); fine = fbm(46, 5, 2.9)
ht = big * 1.6 + mid * 0.7 + fine * 0.16                           # kilometres
dark = np.zeros((H, W), np.float32)


def patch(g, reach, fn):
    """Work on the box round a feature; q is the distance from its middle in units of its radius, b the bearing."""
    r = g[3] / 2
    p, l = np.radians(g[1]), np.radians(g[2])
    dp = reach * r / R
    y0, y1 = int(np.clip((0.5 - (p + dp) / np.pi) * H, 0, H)), int(np.clip((0.5 - (p - dp) / np.pi) * H + 1, 0, H))
    cm = np.cos(min(abs(p) + dp, 1.5707))
    dl = np.pi if cm < 0.02 else min(np.pi, dp / cm * 1.1)
    x0, n = int(np.floor(((l - dl) / (2 * np.pi) + 0.5) * W)), int(np.ceil(dl / np.pi * W)) + 1
    xs = np.arange(x0, x0 + min(n, W)) % W
    a, o = la[y0:y1][:, None], lo[xs][None]
    h = np.sin((a - p) / 2) ** 2 + np.cos(a) * np.cos(p) * np.sin((o - l) / 2) ** 2
    q = 2 * R * np.arcsin(np.sqrt(np.clip(h, 0, 1))) / r
    fn((slice(y0, y1), xs), q.astype(np.float32), r, np.arctan2(np.sin(o - l) * np.cos(a), np.sin(a) * np.cos(p) - np.cos(a) * np.sin(p) * np.cos(o - l)))


def ix(s):
    return np.ix_(np.arange(s[0].start, s[0].stop), s[1])


order = {"PL": 0, "PM": 1, "TA": 1, "VS": 1, "CH": 2, "UN": 2, "MO": 3, "TH": 3, "CM": 4, "LB": 4, "VA": 5, "AA": 6}
DARK = {"Syrtis Major Planum": 1.0, "Acidalia Planitia": .85, "Terra Cimmeria": .42, "Terra Sirenum": .42, "Tyrrhena Terra": .5, "Noachis Terra": .32, "Margaritifer Terra": .5, "Meridiani Planum": .75, "Hesperia Planum": .45, "Utopia Planitia": .4, "Aonia Terra": .4, "Olympia Undae": .7, "Solis Planum": .5, "Coprates Chasma": .35, "Vastitas Borealis": .55, "Nili Fossae": .5, "Arabia Terra": -.5, "Hellas Planitia": -.45, "Elysium Planitia": -.45, "Amazonis Planitia": -.5, "Tharsis Montes": -.45, "Argyre Planitia": -.25, "Isidis Planitia": -.2}
for g in sorted(G, key=lambda g: (order.get(g[4], 5), -g[3])):
    ty = g[4]
    if ty == "AL" or g[3] < 9 or ty == "LN":
        continue
    if g[0] in DARK:
        def f(s, q, r, b, k=DARK[g[0]]):
            i = ix(s); dark[i] += k * (1 - step(0.35, 1.05, q * (1 + 0.55 * mid[i] + 0.25 * fine[i])))
        patch([g[0], g[1], g[2], min(g[3], 3000), ty], 1.7, f)
    if ty == "AA":
        def f(s, q, r, b):
            i = ix(s); D = min(0.36 * r ** 0.42, 4.2)
            q = q * (1 + 0.06 * fine[i])
            z = np.where(q < 1, np.maximum((q ** 2 - 1) * D * 1.5, -0.80 * D) + 0.24 * D, 0.24 * D * np.maximum(q, 1) ** -3.5 * (1 - step(1.8, 2.4, q)))
            if r > 12:
                z = z + 0.42 * D * np.exp(-(q / 0.15) ** 2)
            ht[i] = ht[i] * (1 - 0.6 * (1 - step(0.8, 1.2, q))) + z
            if r > 25:
                dark[i] += 0.16 * (1 - step(0.45, 0.8, q * (1 + 0.5 * fine[i])))
        patch(g, 2.5, f)
    elif ty in ("MO", "TH") and "Mont" not in g[0]:
        top = dict([("Olympus Mons", 22), ("Ascraeus Mons", 15), ("Pavonis Mons", 12), ("Arsia Mons", 13), ("Elysium Mons", 12), ("Alba Mons", 5)]).get(g[0], min(5, g[3] / 45))
        def f(s, q, r, b):
            i = ix(s); q2 = q * (1 + 0.05 * mid[i])
            z = top * np.clip(1 - q2, 0, 1) ** 1.25 + (1.8 * step(1.02, 0.95, q2) if g[0] == "Olympus Mons" else 0)
            ht[i] += z - top * 0.16 * (1 - step(0.10, 0.14, q2)); dark[i] -= 0.22 * (1 - step(0.4, 1.2, q2))
        patch(g, 1.4, f)
    elif ty == "MO":
        def f(s, q, r, b):
            i = ix(s); ht[i] += 2.2 * np.maximum(0, 1 - q / 0.35) * np.abs(fine[i] + 0.2) * 3
        if g[0] != "Tharsis Montes":
            patch(g, 0.6, f)
    elif ty in ("CM", "LB"):
        w = {"Noctis Labyrinthus": 0.30}.get(g[0], 0.13 if g[3] > 400 else 0.22)
        ang = np.radians({"Hebes Chasma": 90, "Juventae Chasma": 0}.get(g[0], 98 if -20 < g[1] < 0 else 80))
        def f(s, q, r, b):
            i = ix(s); u, v = np.abs(q * np.cos(b - ang)), np.abs(q * np.sin(b - ang)) + 0.10 * mid[i] + 0.05 * fine[i]
            m = (1 - step(w * 0.72, w, v)) * (1 - step(0.80, 1.05, u + 0.15 * mid[i]))
            if ty == "LB":
                m = m * step(0.02, 0.10, np.abs(mid[i]) * 0.7 + 0.2 * np.abs(fine[i]))
                m = (1 - step(0.55, 1, q)) * (1 - step(0.03, 0.09, np.abs(mid[i] * 0.6 + fine[i] * 0.8)))
            ht[i] = ht[i] - 6.0 * m; dark[i] += 0.28 * m
        patch(g, 1.15, f)
    elif ty == "VA":
        ang = rng.uniform(0, np.pi)
        def f(s, q, r, b):
            i = ix(s); v = np.abs(q * np.sin(b - ang) + 0.28 * mid[i] + 0.06 * fine[i]); m = (1 - step(0.02, 0.05, v)) * (1 - step(0.8, 1, q))
            ht[i] -= 0.9 * m
        patch(g, 1.0, f)
    elif ty in ("PL", "PM"):
        def f(s, q, r, b, d={"Hellas Planitia": 6.5, "Argyre Planitia": 4.0, "Isidis Planitia": 2.6, "Utopia Planitia": 1.2}.get(g[0], 0.4 if ty == "PL" else 0.0)):
            i = ix(s); k = 1 - step(0.72, 1.08, q * (1 + 0.12 * mid[i])); ht[i] = ht[i] * (1 - 0.55 * k) - d * k
        patch([g[0], g[1], g[2], min(g[3], 3200), ty], 1.3, f)
    elif ty == "CH":
        def f(s, q, r, b):
            i = ix(s); k = 1 - step(0.4, 1, q); ht[i] -= k * (0.5 + 2.2 * np.abs(fine[i])); dark[i] += 0.12 * k
        patch([g[0], g[1], g[2], min(g[3], 900), ty], 1.1, f)
# more small craters in the old south than in the young north
for _ in range(5200):
    la_ = np.degrees(np.arcsin(rng.uniform(-1, 1)))
    if la_ > 25 and rng.random() < 0.75:
        continue
    g = ["", la_, rng.uniform(-180, 180), 11 * rng.random() ** -0.45, "AA"]
    def f(s, q, r, b):
        i = ix(s); D = 0.3 * r ** 0.42
        ht[i] += np.where(q < 1, np.maximum((q ** 2 - 1) * D * 1.4, -0.8 * D) + 0.2 * D, 0.2 * D * np.maximum(q, 1) ** -4)
    patch(g, 1.9, f)
LA = np.broadcast_to(np.degrees(la)[:, None], (H, W))
dk = step(-0.1, 1.0, dark + 0.5 * mid + 0.35 * big + 0.2 * fine)
dust = np.array([0.470, 0.232, 0.112]); bright = np.array([0.630, 0.345, 0.175]); basalt = np.array([0.125, 0.085, 0.066])
br = step(0.0, 0.9, -dark + 0.6 * mid - 0.2)
col = dust[None, None] * (1 - br[..., None]) + bright[None, None] * br[..., None]
col = col * (1 - 0.86 * dk[..., None]) + basalt[None, None] * 0.86 * dk[..., None]
col = col * (1 + 0.30 * fine[..., None] + 0.16 * mid[..., None])
gy, gx = np.gradient(nd.gaussian_filter(ht, 1.0, mode=("nearest", "wrap")), np.pi * R / H)
gx = gx / np.maximum(np.cos(la), 0.06)[:, None]
sl = np.hypot(gx, gy)
col = col * (1 - 0.35 * step(0.03, 0.25, sl))[..., None]
ice = step(80.5, 82.5, LA + 1.6 * mid + 0.8 * fine + 1.3 * np.sin(lo[None] * 1 + (90 - LA) * 0.55)) + step(-84.0, -86.0, LA + 1.5 * mid + 0.8 * fine)
col = col * (1 - ice[..., None]) + np.array([0.82, 0.77, 0.72])[None, None] * ice[..., None]
frost = step(64, 80, np.abs(LA) + 6 * mid) * 0.16 * (1 - ice)
col = col * (1 - frost[..., None]) + 0.6 * frost[..., None]
srgb = np.where(col <= 0.0031308, col * 12.92, 1.055 * np.clip(col, 0, 1) ** (1 / 2.4) - 0.055)
Image.fromarray((np.clip(srgb, 0, 1) * 255).astype(np.uint8)).save(os.path.join(ART, "globe_base.png"))
k = 5.0                                                              # relief is laid on thicker than it is: from space it would hardly show
nx, ny = -gx * k, gy * k
nz = 1 / np.sqrt(1 + nx ** 2 + ny ** 2)
Image.fromarray((np.stack([nx * nz * 0.5 + 0.5, -(ny * nz) * 0.5 + 0.5, nz * 0.5 + 0.5], -1) * 255).astype(np.uint8)).save(os.path.join(ART, "globe_normal.png"))
Image.open(os.path.join(ART, "globe_base.png")).resize((2048, 1024)).save(os.path.join(ART, "preview_globe.png"))
print("globe ok", ht.min(), ht.max())
