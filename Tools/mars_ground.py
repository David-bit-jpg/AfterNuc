# The skin of the ground, four metres square and repeating without a seam: gravel laid from the modelled pebbles, blown sand, dust crust, bare rock.
# Run after mars_rocks.py: /d/SD/venv/Scripts/python.exe -I Tools/mars_ground.py
import os
import cv2
import numpy as np
from scipy import ndimage as nd
OUT = "D:/GameDev/UE5Game/Art/Mars/tex"
os.makedirs(OUT, exist_ok=True)
N, SIZE = 4096, 4.0
PX = SIZE / N
rng = np.random.default_rng(12)
ky, kx = np.meshgrid(np.fft.fftfreq(N) * N, np.fft.rfftfreq(N) * N, indexing="ij")
K = np.sqrt(kx ** 2 + ky ** 2)


def noise(lo, hi, p=1.0, ani=None, seed=0):
    """Repeating noise with waves between lo and hi to the tile; power falls as k^-p."""
    r = np.random.default_rng(seed)
    k = K if ani is None else np.sqrt((kx * ani[0]) ** 2 + (ky * ani[1]) ** 2)
    A = np.where((k >= lo) & (k <= hi), np.maximum(k, 1) ** -p, 0)
    f = np.fft.irfft2(A * (r.normal(size=K.shape) + 1j * r.normal(size=K.shape)), s=(N, N))
    return f / f.std()


def blur(a, s):
    return nd.gaussian_filter(a, s * N / 2048, mode="wrap")


def normal(h):
    gx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) / (2 * PX); gy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) / (2 * PX)
    n = np.stack([-gx, -gy, np.ones_like(h)], -1)
    return n / np.linalg.norm(n, axis=-1, keepdims=True)


def save(name, col, h, rough):
    cav = np.clip(0.5 + (h - blur(h, 10)) / (3 * (h - blur(h, 10)).std() + 1e-9) * 0.35 + (h - blur(h, 40)) / (3 * (h - blur(h, 40)).std() + 1e-9) * 0.3, 0, 1)
    col = col * ((0.82 + 0.26 * cav[..., None]) if name == "ice" else (0.50 + 0.72 * cav[..., None]))
    s = np.clip(col, 0, 1); s = np.where(s <= 0.0031308, s * 12.92, 1.055 * s ** (1 / 2.4) - 0.055)
    cv2.imwrite(f"{OUT}/T_MARS_{name}_base.png", (s[..., ::-1] * 255 + 0.5).astype(np.uint8))
    n = normal(h) * 0.5 + 0.5
    cv2.imwrite(f"{OUT}/T_MARS_{name}_normal.png", (n[..., ::-1] * 255 + 0.5).astype(np.uint8))
    hh = np.clip(0.5 + h / 0.24, 0, 1) if name in ("dust", "gravel") else np.clip((h - np.percentile(h, .1)) / (np.percentile(h, 99.9) - np.percentile(h, .1)), 0, 1)      # the fills: 24 cm from black to white
    cv2.imwrite(f"{OUT}/T_MARS_{name}_orh.png", (np.stack([hh, np.clip(rough, 0, 1), cav], -1) * 255 + 0.5).astype(np.uint8))      # B: height, G: rough, R: open to the sky
    print(name, "colour", col.mean((0, 1)).round(3), "relief %.1f mm" % (h.std() * 1000), flush=True)


DUST, SAND, STONE = np.array([.335, .168, .082]), np.array([.150, .092, .060]), np.array([.135, .105, .085])
g1, g2, g3 = noise(1, 24, 1.1, seed=1), noise(20, 300, 1.0, seed=2), noise(300, 2040, 0.5, seed=3)
def lumps(n, seed):
    """Broken earth and stone from above: flat faces meeting in edges, a little worn. Height 0..1 over its own half width."""
    q = np.random.default_rng(seed); out = []
    yy, xx = np.mgrid[-1:1:128j, -1:1:128j]
    for _ in range(n):
        z = np.full((128, 128), 9.0); e = q.uniform(0.6, 1.0)
        for _k in range(q.integers(7, 13)):
            a, t = q.uniform(0, 2 * np.pi), np.arccos(q.uniform(0.55, 1.0)); d = q.uniform(0.60, 0.92)
            nx, ny, nz = np.sin(t) * np.cos(a), np.sin(t) * np.sin(a) / e, max(np.cos(t), 0.12)
            z = np.minimum(z, (d - nx * xx - ny * yy) / nz)
        m = q.integers(6, 10); o = q.uniform(0, 6.3)
        for _k in range(m):                                  # its sides, all round
            a = o + 2 * np.pi * (_k + q.uniform(-.28, .28)) / m; t = np.radians(q.uniform(52, 72)); d = q.uniform(0.56, 0.84) * np.sin(t)
            z = np.minimum(z, (d - np.sin(t) * (np.cos(a) * xx + np.sin(a) * yy)) / np.cos(t) + 0.05)
        f = nd.gaussian_filter(q.normal(size=(128, 128)), 7); g = nd.gaussian_filter(q.normal(size=(128, 128)), 2.5)
        z = np.minimum(z, 0.95) + 0.10 * f / f.std() * 0.5 + 0.03 * g / g.std()
        r2 = np.sqrt(xx ** 2 + yy ** 2); z = np.where(r2 > 0.98, 0, z)
        z = nd.gaussian_filter(np.maximum(z, 0), 3.2); z = z / max(z.max(), 1e-6) * 0.80      # worn round: a dome, no peak
        gy, gx = np.gradient(z, 2 / 127); z *= min(1.0, 0.65 / np.percentile(np.hypot(gx, gy), 97))      # tan 33 deg
        out.append(np.maximum(z, 0).astype(np.float32))
    return out


def fill(h, sizes, stamps, dens, sink, seed):
    """Lay them down one by one, small ones first; each lies on what is already there."""
    q = np.random.default_rng(seed); n = len(h); who = np.zeros((n, n), np.float32); on = np.zeros((n, n), np.float32); big = np.zeros((n, n), np.float32)
    for s in sizes:
        cx, cy = q.random(2) * n
        if q.random() > dens[int(cy), int(cx)]:
            continue
        r = max(2, int(np.ceil(s / PX))); d = 2 * r + 1
        a = cv2.warpAffine(stamps[q.integers(len(stamps))], cv2.getRotationMatrix2D((63.5, 63.5), float(q.random() * 360), 1.0), (128, 128))
        a = cv2.resize(a, (d, d), interpolation=cv2.INTER_AREA if d < 128 else cv2.INTER_CUBIC) * s * q.uniform(0.6, 1.15)
        w = np.ix_((np.arange(d) + int(cy) - r) % n, (np.arange(d) + int(cx) - r) % n)
        m = a > s * 0.05; z0 = np.percentile(h[w], 35) - s * q.uniform(*sink)
        m &= z0 + a > h[w]
        h[w] = np.where(m, z0 + a, h[w]); who[w] = np.where(m, q.random(), who[w]); on[w] = np.where(m, 1, on[w]); big[w] = np.where(m, s, big[w])
    fine = noise(90, 900, 0.75, seed=seed + 1) if n == N else 0
    h += on * np.clip(big * 0.020, 0, 0.0016) * fine
    return who, on, big


def power(n, lo, hi, b, seed):
    z = lo * (1 - np.random.default_rng(seed).random(n)) ** (-1 / b)
    return np.sort(z[z < hi])


LUMP = lumps(28, 5)
# loose earth: crumbs and clods of it, the same stuff as what lies between them
h = 0.016 * noise(1, 14, 1.2, seed=61) + 0.0035 * noise(12, 120, 1.0, seed=62) + 0.0007 * g2 + 0.00028 * g3
dn = np.clip(0.62 + 0.42 * noise(1, 9, 1, seed=63), 0.04, 1)
who, on, big = fill(h, power(150000, 0.004, 0.03, 2.6, 64), LUMP, dn, (0.15, 0.5), 65)
stone = (who * 13 % 1 > 0.93) & (on > 0) & (big < 0.02)
v = who[..., None]; hi = np.clip((h - blur(h, 12)) / 0.010, -1, 1)[..., None]
c = DUST * (0.60 + 0.42 * v + 0.16 * hi) * (1 + 0.06 * g3[..., None]) * np.stack([1 + 0.06 * (who * 7 % 1), np.ones_like(who), 1 - 0.10 * (who * 7 % 1)], -1)
c = np.where(on[..., None] > 0, c, DUST * (0.66 + 0.05 * g2[..., None] + 0.08 * g3[..., None]))
c = np.where(stone[..., None], STONE * (0.45 + 1.0 * v) * (0.85 + 0.3 * hi) + DUST * 0.15, c)
save("dust", c, h, np.where(stone, 0.80, 0.95))
# sand: ripples across the wind, sharp on one side, running together and parting
y, x = np.mgrid[0:N, 0:N] / N
ph = 26 * x + 0.60 * noise(1, 5, 1.2, seed=21) + 0.16 * noise(5, 20, 1.2, seed=22)
t = ph % 1; rip = np.where(t < 0.68, t / 0.68, (1 - t) / 0.32); rip = blur(rip ** 1.25, 3)
amp = np.clip(0.75 + 0.35 * noise(1, 6, 1, seed=23), 0.15, 1.5)
h = 0.011 * rip * amp + 0.0025 * noise(2, 30, 1.2, seed=24) + 0.00035 * g3
crest = np.clip((rip - 0.55) * 2, 0, 1)[..., None]
save("sand", SAND * (1 + 0.10 * g1[..., None] * 0.5 + 0.10 * g3[..., None]) * (1 - crest * 0.12) + DUST * 0.20 * (1 - crest), h, 0.90 + 0.03 * g3)
# stony ground: the same, but the lumps are stone, up to the size of a head, close together
P8 = [cv2.resize(x, (128, 128)) for x in np.load("D:/GameDev/UE5Game/Art/Mars/mesh/pebbles.npy")]
h = 0.010 * noise(1, 18, 1.1, seed=31) + 0.0025 * noise(12, 120, 1, seed=34) + 0.0006 * g2 + 0.00025 * g3
dn = np.clip(0.72 + 0.4 * noise(1, 8, 1, seed=33), 0.05, 1)
who, on, big = fill(h, power(60000, 0.004, 0.022, 1.6, 35), P8, dn, (0.05, 0.4), 36)
hi = np.clip((h - blur(h, 14)) / 0.012, 0, 1)[..., None]; v = who[..., None]
st = STONE * (0.35 + 1.15 * v) * (1 + 0.10 * g3[..., None]) * np.stack([1 + 0.28 * (who * 7 % 1), np.ones_like(who), 1 - 0.16 * (who * 7 % 1)], -1)
c = np.where(on[..., None] > 0, st * (0.55 + 0.45 * hi) + DUST * (0.10 + 0.30 * (1 - hi)), DUST * 0.62 * (1 + 0.06 * g2[..., None] + 0.08 * g3[..., None]))
save("gravel", c, h, np.where(on > 0, 0.80, 0.95))
# bare rock: bedded and weathered, cracked into plates, dust in the cracks
h = 0.030 * noise(1, 12, 1.25, (0.8, 1.2), 41) + 0.006 * noise(10, 90, 1.1, (0.85, 1.15), 42) + 0.0016 * noise(90, 500, 0.9, seed=43) + 0.0004 * g3
st_ = np.abs(((h / 0.016) % 1) - 0.5) * 2; h = h * 0.65 + 0.012 * np.floor(h / 0.016) * 0.5 + 0.003 * blur(st_, 2)
pts = rng.random((70, 2)) * N; pa = np.concatenate([pts + [a * N, b * N] for a in (-1, 0, 1) for b in (-1, 0, 1)])
from scipy.spatial import cKDTree
wx, wy = x * N + 52 * noise(2, 12, 1.1, seed=44) + 12 * noise(12, 80, 1, seed=45), y * N + 52 * noise(2, 12, 1.1, seed=46) + 12 * noise(12, 80, 1, seed=47)
dd, ii = cKDTree(pa).query(np.stack([wy.ravel(), wx.ravel()], -1), k=2, workers=8)
e = (dd[:, 1] - dd[:, 0]).reshape(N, N); pl = (ii[:, 0] % 70).reshape(N, N) / 70.0
cr = np.exp(-(e / 14.0) ** 2); h = h + 0.016 * (pl - 0.5) - 0.030 * cr
pit = np.clip(noise(120, 800, 0.4, seed=48) - 1.7, 0, 1); h -= 0.006 * pit
sh = blur(h, 22); low = np.clip((sh - h) / 0.014, 0, 1)[..., None]
c = np.array([.205, .125, .080]) * (0.72 + 0.5 * pl[..., None]) * (1 + 0.10 * noise(2, 40, 1, (0.8, 1.2), 49)[..., None] + 0.07 * g3[..., None]); c = c * (1 - low) + DUST * 0.75 * low
save("rock", c, h, 0.82 + 0.1 * low[..., 0])
# frozen air and old ice: grainy, cracked
h = 0.008 * noise(1, 16, 1.2, seed=51) + 0.0014 * noise(20, 200, 1, seed=52) + 0.0003 * g3
cr = np.exp(-(noise(3, 30, 1.2, seed=53) / 0.025) ** 2); h -= 0.005 * cr
save("ice", np.array([.60, .60, .62]) * (1 + 0.05 * g1[..., None] + 0.05 * g3[..., None]) * (1 - 0.35 * cr[..., None] * np.array([.6, .8, 1.0])[::-1]), h, 0.55 + 0.12 * noise(4, 60, 1, seed=54) - 0.1 * cr)

# grit: what one sees kneeling, sixty centimetres square, grain by grain from a third of a millimetre to a centimetre
N, SIZE = 2048, 0.61
PX = SIZE / N
ky, kx = np.meshgrid(np.fft.fftfreq(N) * N, np.fft.rfftfreq(N) * N, indexing="ij")
K = np.sqrt(kx ** 2 + ky ** 2)
P = np.load("D:/GameDev/UE5Game/Art/Mars/mesh/pebbles.npy")
rng = np.random.default_rng(77)
h = 0.0016 * noise(2, 30, 1.1, seed=71) + 0.00022 * noise(30, 400, 0.8, seed=72) + 0.00010 * noise(400, 1020, 0.3, seed=73)
who = 0.5 + 0.12 * noise(400, 1020, 0.2, seed=74); on = np.zeros((N, N), np.float32); who = who.astype(np.float32)
sizes = np.sort(0.00055 * (1 - rng.random(120000)) ** (-1 / 2.2)); sizes = sizes[sizes < 0.013]
for s in sizes:
    cx, cy = rng.random(2) * N
    r = max(2, int(np.ceil(s / PX))); d = 2 * r + 1
    a = cv2.warpAffine(P[rng.integers(len(P))], cv2.getRotationMatrix2D((47.5, 47.5), float(rng.random() * 360), 1.0), (96, 96))
    a = cv2.resize(a, (d, d), interpolation=cv2.INTER_AREA) * s * rng.uniform(0.6, 1.05)
    q = np.ix_((np.arange(d) + int(cy) - r) % N, (np.arange(d) + int(cx) - r) % N)
    z = np.where(a > s * 0.03, np.median(h[q]) - s * rng.uniform(0.0, 0.3) + a, -1); m = z > h[q]
    h[q] = np.where(m, z, h[q]); who[q] = np.where(m, rng.random(), who[q]); on[q] = np.where(m, 1, on[q])
v = who[..., None]
c = np.where(on[..., None] > 0, (STONE * 0.55 + DUST * 0.45) * (0.35 + 1.35 * v * v + 0.25 * v) * np.stack([1 + 0.2 * (who * 7 % 1), np.ones_like(who), 1 - 0.15 * (who * 7 % 1)], -1), DUST * (0.45 + 0.75 * v))
save("grit", c, h, np.where(on > 0, 0.82, 0.96))
