# What lies on Mars, modelled: every piece one closed skin (a ball or a block pushed into shape along its own rays, so it can never cut itself).
# Units are metres. Vertex colour: R how hollow the place is (cavities), G which layer of the stone, B how far above its own base (dust gathers low).
# Run: blender -b --factory-startup -P Tools/mars_rocks.py [-- preview]
import bpy, bmesh, math, os, sys, random
import numpy as np
from mathutils import Vector
OUT = "D:/GameDev/UE5Game/Art/Mars/mesh"
os.makedirs(OUT, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
ONLY = [x for x in os.environ.get("ROCK_ONLY", "").split(",") if x]
MAT = bpy.data.materials.new("rock")
T = np.random.default_rng(7).random((64, 64, 64)).astype(np.float32)


def vn(p):
    i = np.floor(p).astype(np.int64); f = p - i; f = f * f * f * (f * (f * 6 - 15) + 10); r = 0
    for a in (0, 1):
        for b in (0, 1):
            for c in (0, 1):
                r = r + T[(i[:, 0] + a) & 63, (i[:, 1] + b) & 63, (i[:, 2] + c) & 63] * (f[:, 0] if a else 1 - f[:, 0]) * (f[:, 1] if b else 1 - f[:, 1]) * (f[:, 2] if c else 1 - f[:, 2])
    return r * 2 - 1


def fbm(p, o=5, g=0.5):
    s, a = 0, 1.0
    for k in range(o):
        s = s + a * vn(p + 17.3 * k); p = p * 2.03; a *= g
    return s


def ridge(p, o=4):
    s, a = 0, 1.0
    for k in range(o):
        s = s + a * (1 - np.abs(vn(p + 9.1 * k))); p = p * 2.1; a *= 0.5
    return s


def worley(p, seed=0):
    """Distances to the nearest and second nearest of scattered points, one to a cell."""
    i = np.floor(p).astype(np.int64)
    d1 = np.full(len(p), 9.0); d2 = d1.copy(); who = np.zeros(len(p), np.int64)
    for a in (-1, 0, 1):
        for b in (-1, 0, 1):
            for c in (-1, 0, 1):
                q = i + np.array([a, b, c]); h = lambda k: T[(q[:, 0] * 3 + k + seed) & 63, (q[:, 1] * 5 + k * 7) & 63, (q[:, 2] * 7 + k * 11) & 63]
                d = np.linalg.norm(q + np.stack([h(1), h(2), h(3)], -1) - p, axis=1)
                w = d < d1
                d2 = np.where(w, d1, np.minimum(d2, d)); d1 = np.where(w, d, d1); who = np.where(w, (h(5) * 4096).astype(np.int64), who)
    return d1, d2, who


BALL = {}


def ball(n):
    """A cube blown up to a ball: even squares all over, better than an icosphere for layers and cracks."""
    if n in BALL:
        return BALL[n]
    key, V, F = {}, [], []
    def v(p):
        k = tuple(int(round(x * n)) for x in p)
        if k not in key:
            key[k] = len(V); V.append(p)
        return key[k]
    for ax in range(3):
        for s in (-1, 1):
            g = [[0] * (n + 1) for _ in range(n + 1)]
            for j in range(n + 1):
                for i in range(n + 1):
                    a, b = 2 * i / n - 1, 2 * j / n - 1
                    p = [0, 0, 0]; p[ax] = s; p[(ax + 1) % 3] = a; p[(ax + 2) % 3] = b
                    g[j][i] = v(tuple(p))
            for j in range(n):
                for i in range(n):
                    q = (g[j][i], g[j][i + 1], g[j + 1][i + 1], g[j + 1][i])
                    F.append(q if s > 0 else q[::-1])
    P = np.array(V); P = np.tan(P * math.pi / 4)
    BALL[n] = (P / np.linalg.norm(P, axis=1)[:, None], F, np.array(V))
    return BALL[n]


def normals(P, F):
    f = np.array(F); n = np.cross(P[f[:, 2]] - P[f[:, 0]], P[f[:, 3]] - P[f[:, 1]]); N = np.zeros_like(P)
    for k in range(4):
        np.add.at(N, f[:, k], n)
    return N / np.maximum(np.linalg.norm(N, axis=1)[:, None], 1e-12)


def cavity(P, F):
    """How far below its neighbours' mean a point lies, at two sizes."""
    f = np.array(F); N = normals(P, F)
    e = np.concatenate([f[:, [0, 1]], f[:, [1, 2]], f[:, [2, 3]], f[:, [3, 0]]])
    cnt = np.bincount(np.concatenate([e[:, 0], e[:, 1]]), minlength=len(P)).astype(float)
    def mean(X):
        S = np.zeros_like(X)
        np.add.at(S, e[:, 0], X[e[:, 1]]); np.add.at(S, e[:, 1], X[e[:, 0]])
        return S / cnt[:, None]
    el = np.linalg.norm(P[e[:, 0]] - P[e[:, 1]], axis=1).mean()
    Q = P; out = 0
    for k, w in ((2, 1.0), (10, 0.6), (30, 0.4)):
        while k:
            Q = mean(Q); k -= 1
        out = out + w * np.clip(((Q - P) * N).sum(1) / el, -2, 2)
    return np.clip(0.5 + 0.35 * out, 0, 1)


def build(name, P, F, layer=None, sink=0.0):
    if ONLY and name not in ONLY:
        return None
    P = P.copy()
    z0 = np.percentile(P[:, 2], 2)
    P[:, 2] -= z0 + sink * (P[:, 2].max() - z0)                    # it sits sunk a little, as stones do
    cv = cavity(P, F); hi = np.clip(P[:, 2] / max(P[:, 2].max(), 1e-6), 0, 1)
    layer = np.zeros(len(P)) if layer is None else layer
    m = bpy.data.meshes.new(name); m.from_pydata(P.tolist(), [], F); m.update()
    m.materials.append(MAT)
    ca = m.color_attributes.new("Col", "BYTE_COLOR", "CORNER")
    li = np.zeros(len(m.loops), np.int32); m.loops.foreach_get("vertex_index", li)
    c = np.stack([cv, np.clip(layer, 0, 1), hi, np.ones(len(P))], -1)[li]
    ca.data.foreach_set("color_srgb", c.astype(np.float32).ravel())
    m.polygons.foreach_set("use_smooth", np.ones(len(F), bool))
    o = bpy.data.objects.new(name, m); bpy.context.scene.collection.objects.link(o)
    uv = m.uv_layers.new(name="UV"); w = P[li][:, :2]; uv.data.foreach_set("uv", (w / 2.0).astype(np.float32).ravel())
    # one piece, closed, right way out
    bm = bmesh.new(); bm.from_mesh(m); seen = set(); st = [bm.verts[0] if False else next(iter(bm.verts))]
    while st:
        v = st.pop()
        if v.index in seen:
            continue
        seen.add(v.index); st.extend(e.other_vert(v) for e in v.link_edges)
    op = sum(1 for e in bm.edges if len(e.link_faces) != 2); vol = bm.calc_volume(signed=True)
    assert len(seen) == len(bm.verts) and vol > 0, (name, len(seen), len(bm.verts), op, vol)
    bm.free()
    print("ROCK %-22s %6d faces  %.2f x %.2f x %.2f m  one piece, closed" % (name, len(F), *(P.max(0) - P.min(0))))
    return o


def cut(D, rnd, n, flat=1.0, lo=0.62, hi=1.0, sharp=22.0):
    """How far the rays run before they meet one of n flat faces: a broken stone. Edges a little worn."""
    r = np.zeros(len(D))
    acc = np.zeros(len(D))
    for _ in range(n):
        v = np.array([rnd.gauss(0, 1), rnd.gauss(0, 1), rnd.gauss(0, 1) * flat]); v /= np.linalg.norm(v)
        d = rnd.uniform(lo, hi)
        t = np.maximum(D @ v, 1e-4) / d
        acc = acc + t ** sharp
    return 1 / np.maximum(acc, 1e-12) ** (1 / sharp)


def along(P, F, d):
    return P + normals(P, F) * d[:, None]


def pits(P, size, depth, seed):
    d1, _, w = worley(P / size, seed); r = 0.22 + 0.22 * ((w % 97) / 97.0); on = (w % 5) < 3
    q = np.clip(d1 / r, 0, 1.6)
    return -depth * size * on * np.where(q < 1, (1 - q * q), 0) + depth * size * 0.12 * on * np.exp(-((q - 1.08) / 0.12) ** 2)


def basalt(name, seed, n, ax, faces, vesic):
    rnd = random.Random(seed); D, F, _ = ball(n)
    r = cut(D, rnd, faces, 0.9, 0.60, 1.0, 26)
    P = D * np.minimum(r, 1.35)[:, None] * np.array(ax)
    s = min(ax)
    P = along(P, F, s * 0.040 * fbm(P / s * 1.3 + seed, 4))
    P = along(P, F, -s * 0.05 * np.maximum(0, ridge(P / s * 2.2 + seed * 3, 3) - 1.25))
    # broken in conchoidal scoops
    d1, d2, w = worley(P / s * 1.7 + seed, seed); P = along(P, F, -s * 0.085 * np.clip(0.5 - d1, 0, 1) * ((w % 3) > 0) + s * 0.03 * np.clip(d2 - d1, 0, 0.18) / 0.18)
    P = along(P, F, s * 0.011 * fbm(P / s * 9 + seed, 4))
    if vesic:
        P = along(P, F, pits(P, s * 0.11, 0.30 * vesic, seed)); P = along(P, F, pits(P, s * 0.05, 0.30 * vesic, seed + 5))
    return build(name, P, F, sink=0.10)


def strata(P, up, step, seed, depth):
    """Beds of stone, soft and hard by turns: the soft ones weathered back."""
    z = P @ up + 0.16 * step * fbm(P / (step * 6) + seed, 3)
    k = z / step; i = np.floor(k); f = k - i
    h = T[(i.astype(np.int64) * 7 + seed) & 63, seed & 63, 3]
    h2 = T[(i.astype(np.int64) * 7 + 7 + seed) & 63, seed & 63, 3]
    w = np.clip((f - 0.80) / 0.20, 0, 1); w = w * w * (3 - 2 * w)
    hard = h * (1 - w) + h2 * w
    return (hard - 0.6) * depth - depth * 0.30 * np.exp(-np.minimum(f, 1 - f) ** 2 / 0.004), hard


def solid(name, f, lo, hi, vox, sink, layer=None):
    """A stone described by how far every place is from its skin; the skin is then drawn through."""
    if ONLY and name not in ONLY:
        return None
    import openvdb as vdb
    lo, hi = np.array(lo, float), np.array(hi, float)
    n = np.ceil((hi - lo) / vox).astype(int) + 1
    # first roughly, then finely only where the skin runs
    K = 4
    m = (n + K - 1) // K + 1
    G = lambda a, b, c: np.stack(np.meshgrid(a, b, c, indexing="ij"), -1).reshape(-1, 3)
    R = f(G(np.arange(m[0]), np.arange(m[1]), np.arange(m[2])) * vox * K + lo).reshape(m).astype(np.float32)
    A = np.empty(n, np.float32)
    for bx in range(m[0] - 1):
        for by in range(m[1] - 1):
            for bz in range(m[2] - 1):
                c = R[max(0, bx - 1):bx + 3, max(0, by - 1):by + 3, max(0, bz - 1):bz + 3]
                A[bx * K:bx * K + K, by * K:by * K + K, bz * K:bz * K + K] = 4 * vox if c.min() > 0 else -4 * vox if c.max() < 0 else 0
    w = np.argwhere(A == 0)
    for k in range(0, len(w), 400000):
        q = w[k:k + 400000]; A[q[:, 0], q[:, 1], q[:, 2]] = f(q * vox + lo)
    A[0], A[-1], A[:, 0], A[:, -1], A[:, :, 0], A[:, :, -1] = (vox,) * 6
    A = np.clip(A, -4 * vox, 4 * vox)
    g = vdb.FloatGrid(4 * vox); g.copyFromArray(A, tolerance=0.0)
    V, Q = g.convertToQuads(0.0)
    P = np.asarray(V, float) * vox + lo; Q = np.asarray(Q, np.int64)
    # only the one big piece; crumbs fall away
    par = np.arange(len(P))
    e = np.concatenate([Q[:, [0, 1]], Q[:, [1, 2]], Q[:, [2, 3]]])
    while True:
        m = np.minimum(par[e[:, 0]], par[e[:, 1]]); q = par.copy()
        np.minimum.at(q, e[:, 0], m); np.minimum.at(q, e[:, 1], m); q = q[q]
        if (q == par).all():
            break
        par = q
    big = np.bincount(par).argmax(); keep = par == big; idx = np.cumsum(keep) - 1
    Q = idx[Q[keep[Q[:, 0]]]]; P = P[keep]
    # where the skin touches itself along one line, the two sides are given their own points
    e = np.sort(np.concatenate([Q[:, [0, 1]], Q[:, [1, 2]], Q[:, [2, 3]], Q[:, [3, 0]]]), axis=1)
    u, c = np.unique(e, axis=0, return_counts=True)
    print("  shared edges", int((c != 2).sum()))
    vol = (P[Q[:, 0]] * np.cross(P[Q[:, 1]], P[Q[:, 2]])).sum() + (P[Q[:, 0]] * np.cross(P[Q[:, 2]], P[Q[:, 3]])).sum()
    if vol < 0:
        Q = Q[:, ::-1]
    return build(name, P, [tuple(x) for x in Q.tolist()], None if layer is None else layer(P), sink)


def h1(i, seed, k=3):
    i = i.astype(np.int64)
    return T[(i * 7 + seed) & 63, (i // 64 + seed * 3) & 63, k]


def vor2(x, y, seed):
    """Cracked into blocks: nearest, second nearest, whose block."""
    q = np.stack([x, y], -1); i = np.floor(q); b1 = np.full(len(q), 9.0); b2 = b1.copy(); who = np.zeros(len(q), np.int64)
    for a in (-1, 0, 1):
        for b in (-1, 0, 1):
            g = i + np.array([a, b]); k = (g[:, 0] * 37 + g[:, 1] * 101 + seed * 13).astype(np.int64) & 4095
            o = np.stack([T[k & 63, k >> 6, 1], T[k & 63, k >> 6, 2]], -1) * 0.8 + 0.1
            d = np.linalg.norm(g + o - q, axis=1); c = d < b1
            b2 = np.where(c, b1, np.minimum(b2, d)); b1 = np.where(c, d, b1); who = np.where(c, k, who)
    return b1, b2, who


def beds(P, seed, thick, dip=(0.06, 0.03)):
    """Which bed a place is in, and how near its edge: beds of unequal thickness, gently warped."""
    z = P[:, 2] + dip[0] * P[:, 0] + dip[1] * P[:, 1] + thick * 0.35 * vn(np.stack([P[:, 0] / (thick * 7), P[:, 1] / (thick * 7), P[:, 0] * 0 + seed], -1))
    u = z / thick + 0.32 * np.sin(z / thick * 1.9 + seed) + 0.2 * np.sin(z / thick * 4.3 + 2 * seed)
    b = np.floor(u); f = u - b
    return b, np.minimum(f, 1 - f) * thick


def rough(P, s, seed):
    return 0.55 * vn(P / s + seed) + 0.28 * vn(P / s * 2.3 + seed) + 0.17 * vn(P / s * 5.3 + seed)


def ledge(name, seed, n, ax):
    """An outcrop: hard beds standing out over soft ones, broken along joints into blocks, stepping back as it rises."""
    th = ax[2] * 0.30
    def f(P):
        x, y, z = P.T
        b, e = beds(P, seed, th)
        hard = h1(b, seed)
        wx, wy = x + th * 0.8 * vn(np.stack([x / th * 0.5, y / th * 0.5, b * 3.3], -1)), y + th * 0.8 * vn(np.stack([x / th * 0.5 + 9, y / th * 0.5, b * 3.3], -1))
        k = 1.5 + 3.5 * h1(b, seed, 9)
        j1, j2, who = vor2(wx / (th * k * 1.3) + 0.35 * b, wy / (th * k) + 0.17 * b, seed + (b.astype(np.int64) % 5))
        blk = T[who & 63, who >> 6, 7]
        out = 0.55 * th * (hard - 0.5) * 1.6 + (blk - 0.5) * th * 0.75
        wob = ax[1] * 0.30 * vn(np.stack([x / ax[0] * 2.1 + seed, z * 0.15 / ax[2], x * 0], -1)) + ax[1] * 0.10 * vn(np.stack([x / ax[0] * 7 + seed, z * 0.2, x * 0], -1))
        front = -ax[1] + 0.30 * ax[1] * (z / ax[2] + 1) + wob
        dy = front - y - out
        side = np.abs(x) - (ax[0] * (1 - 0.10 * (z / ax[2] + 1)) + 0.8 * out + 0.2 * ax[0] * vn(np.stack([y / ax[1] * 2, z * 0.1, x * 0 + seed], -1)))
        back = y - ax[1] * (1 + 0.1 * vn(np.stack([x, z, x * 0], -1) / ax[1]))
        topz = ax[2] * (0.80 + 0.14 * vn(np.stack([x / ax[0] * 2, y / ax[1] * 1.5, x * 0 + seed + 5], -1))) - 0.5 * th * (blk > 0.72) * 1.0
        d = np.maximum.reduce([dy * 0.8, side * 0.8, back, z - topz, -ax[2] - z])
        skin = np.exp(-np.maximum(-d, 0) / (th * 0.5))
        d = d + skin * (th * 0.26 * np.exp(-(e / (th * 0.055)) ** 2) + th * 0.22 * np.exp(-((j2 - j1) * k / 0.045) ** 2) * (hard > 0.3))
        fb, fe = beds(P, seed + 3, th * 0.15)
        d = d + skin * th * (0.10 * (0.5 - h1(fb, seed + 1)) + 0.04 * np.exp(-(fe / (th * 0.02)) ** 2)) * np.clip(1.25 - hard, 0, 1)
        c1, c2, cw = worley(P / (th * 0.75) + seed, seed); d = d + skin * th * 0.16 * np.clip(0.55 - c1, 0, 1) * ((cw % 3) == 0)
        return d - th * 0.10 * rough(P, th * 0.42, seed) - th * 0.016 * vn(P / th * 22)
    return solid(name, f, (-ax[0] * 1.35, -ax[1] * 1.7, -ax[2] * 1.05), (ax[0] * 1.35, ax[1] * 1.35, ax[2] * 1.15), max(ax) / n, 0.16, lambda P: h1(beds(P, seed, th)[0], seed))


def slab(name, seed, n, ax):
    """A plate broken off a bed: flat, angular, split in two or three sheets that end at different places."""
    rnd = random.Random(seed); sides = [(2 * math.pi * (k + rnd.uniform(-.3, .3)) / 7, rnd.uniform(.72, 1)) for k in range(7)]
    def f(P):
        x, y, z = P[:, 0] / ax[0], P[:, 1] / ax[1], P[:, 2]
        th = ax[2] * 0.62; b, e = beds(P, seed, th, (0.03, 0.02)); ins = (h1(b, seed) - 0.5) * 0.16
        d = np.maximum.reduce([(x * math.cos(a) + y * math.sin(a) - r) for a, r in sides]) - ins + 0.05 * vn(np.stack([x * 3, y * 3, b * 1.7 + seed], -1)) + 0.02 * vn(np.stack([x * 11, y * 11, b + 0.5], -1))
        dz = np.abs(z - 0.16 * ax[2] * vn(np.stack([x * 1.5, y * 1.5, x * 0 + seed], -1))) - ax[2] * (1 + 0.16 * vn(np.stack([x * 4, y * 4, x * 0], -1)))
        j1, j2, who = vor2(x * 1.7 + seed, y * 1.4, seed)
        d = np.maximum(d * min(ax[:2]) * 0.9, dz)
        skin = np.exp(-np.maximum(-d, 0) / (ax[2] * 0.35))
        vein = np.exp(-(vn(np.stack([x * 1.6, y * 1.6, x * 0 + 40], -1)) / 0.03) ** 2)
        return d + skin * (ax[2] * 0.30 * np.exp(-((j2 - j1) / 0.030) ** 2) + th * 0.25 * np.exp(-(e / (th * 0.08)) ** 2) - ax[2] * 0.10 * vein) - ax[2] * 0.06 * rough(P, ax[2] * 1.2, seed)
    return solid(name, f, (-ax[0] * 1.2, -ax[1] * 1.2, -ax[2] * 1.6), (ax[0] * 1.2, ax[1] * 1.2, ax[2] * 1.6), max(ax) / n, 0.2, lambda P: h1(beds(P, seed, ax[2] * .62, (.03, .02))[0], seed))


def ventifact(name, seed, n, ax):
    """Ground by blown sand: keeled, fluted along the wind."""
    rnd = random.Random(seed); D, F, _ = ball(n)
    acc = 0
    for v, d in (((.75, .1, .66), .72), ((-.85, .15, .5), .80), ((.1, .85, .52), .7), ((.05, -.9, .42), .72), ((0, 0, -1), .5), ((-.3, -.2, .93), .74)):
        v = np.array(v) + [rnd.uniform(-.12, .12) for _ in range(3)]; v = v / np.linalg.norm(v)
        acc = acc + (np.maximum(D @ v, 1e-4) / d) ** 20
    P = D * np.minimum(1 / acc ** (1 / 20), 1.4)[:, None] * np.array(ax)
    s = min(ax)
    P = along(P, F, s * 0.06 * fbm(P / s * 1.2 + seed, 3))
    fl = np.stack([P[:, 0] * 0.5, P[:, 1] * 6.5 + 0.8 * vn(P / s * 1.2), P[:, 2] * 6.5], -1) / s
    up = np.clip(normals(P, F)[:, 2] + 0.55, 0, 1)
    P = along(P, F, up * (-s * 0.055 * np.maximum(0, ridge(fl + seed, 3) - 1.1)))
    P = along(P, F, pits(P * np.array([0.35, 1, 1]), s * 0.10, 0.28, seed) * up)
    P = along(P, F, s * 0.007 * fbm(P / s * 16 + seed, 3))
    return build(name, P, F, sink=0.12)


def columns(name, seed, n, ax):
    """Cooled lava in pillars, broken off across at different heights."""
    w = ax[0] * 0.15
    def f(P):
        x, y, z = P.T; lean = 0.10 * z
        j1, j2, who = vor2((x + lean) / w, y / w, seed)
        h = T[who & 63, who >> 6, 5]; r = np.sqrt((x / ax[0]) ** 2 + (y / ax[1]) ** 2)
        top = ax[2] * (1.0 - 1.0 * np.clip(r - 0.30, 0, 1) - 0.60 * h * h) + 0.06 * w * ((x + lean) / w * (h - .5) + y / w * (T[who & 63, who >> 6, 6] - .5))
        g = (j2 - j1) * w * 0.5
        d = np.maximum.reduce([z - top, (r + 0.16 * (h - .5) - 0.97) * ax[0] * 0.7, -ax[2] * 0.75 - z])
        ring = np.abs(((z / w * 1.3 + 3 * h) % 1) - 0.5)
        d = d + np.exp(-np.maximum(-d, 0) / (w * 0.45)) * w * (0.30 * np.exp(-(g / (w * 0.022)) ** 2) + 0.05 * np.exp(-(ring / 0.05) ** 2))
        return d - w * 0.030 * rough(P, w * 0.5, seed)
    return solid(name, f, (-ax[0] * 1.15, -ax[1] * 1.15, -ax[2] * 0.85), (ax[0] * 1.15, ax[1] * 1.15, ax[2] * 1.2), max(ax) / n, 0.12, lambda P: P[:, 2] * 0 + 0.5)


def ice(name, seed, n, ax):
    rnd = random.Random(seed); D, F, _ = ball(n)
    P = D * np.minimum(cut(D, rnd, 15, 0.8, 0.62, 0.95, 34), 1.3)[:, None] * np.array(ax); s = min(ax)
    st, lay = strata(P, np.array([0.1, 0.05, 1.0]), s * 0.26, seed, s * 0.07)
    P = along(P, F, st * (1 - np.abs(normals(P, F)[:, 2])))
    d1, d2, w = worley(P / s * 2.4 + seed, seed); P = along(P, F, -s * 0.06 * np.clip(0.55 - d1, 0, 1))
    P = along(P, F, s * 0.010 * fbm(P / s * 7 + seed, 3))
    return build(name, P, F, lay, sink=0.12)


def pebble(name, seed, n, ax, rough):
    rnd = random.Random(seed); D, F, _ = ball(n)
    P = D * np.minimum(cut(D, rnd, 14, 1.0, 0.70, 1.0, 12 if rough < .5 else 24), 1.25)[:, None] * np.array(ax); s = min(ax)
    P = along(P, F, s * (0.05 * fbm(P / s * 1.6 + seed, 3) + 0.03 * rough * fbm(P / s * 6 + seed, 3)))
    return build(name, P, F, sink=0.16)


ALL = []
for k, (ax, fc, vs) in enumerate([((.72, .50, .40), 11, .55), ((.90, .50, .46), 9, 0), ((.62, .52, .50), 12, .35), ((1.0, .72, .44), 10, 0), ((.74, .60, .56), 8, 0), ((.92, .62, .48), 13, .25)]):
    ALL.append(basalt("SM_MARS_basalt%d" % k, 11 + k * 7, 96, ax, fc, vs))
for k, ax in enumerate([(1.1, .85, .13), (1.5, 1.0, .18), (.8, .7, .09)]):
    ALL.append(slab("SM_MARS_slab%d" % k, 5 + k * 3, 80, ax))
for k, ax in enumerate([(5.2, 2.4, 1.1), (3.4, 2.0, 1.5), (7.5, 3.0, 1.6)]):
    ALL.append(ledge("SM_MARS_ledge%d" % k, 21 + k * 5, 190 if k == 0 else 120 if k == 1 else 230, ax))
for k, ax in enumerate([(.62, .42, .40), (.9, .5, .36), (.5, .46, .5)]):
    ALL.append(ventifact("SM_MARS_vent%d" % k, 31 + k * 3, 100, ax))
for k, ax in enumerate([(.9, .7, .5), (1.3, .9, .9), (.6, .5, .6)]):
    ALL.append(ice("SM_MARS_ice%d" % k, 51 + k * 3, 90, ax))
for k, (ax, ro) in enumerate([((.10, .08, .06), 1), ((.09, .09, .07), .2), ((.12, .07, .05), 1), ((.08, .07, .065), .6), ((.11, .09, .04), .4)]):
    ALL.append(pebble("SM_MARS_pebble%d" % k, 61 + k, 14, ax, ro))
ALL.append(pebble("SM_MARS_clod0", 91, 34, (.25, .22, .20), 1))
ALL = [o for o in ALL if o]
if "preview" in sys.argv:
    m = MAT; m.use_nodes = True; nt = m.node_tree; b = nt.nodes["Principled BSDF"] if "Principled BSDF" in nt.nodes else nt.nodes.new("ShaderNodeBsdfPrincipled")
    at = nt.nodes.new("ShaderNodeVertexColor"); at.layer_name = "Col"; sp = nt.nodes.new("ShaderNodeSeparateColor"); nt.links.new(at.outputs[0], sp.inputs[0])
    rp = nt.nodes.new("ShaderNodeValToRGB"); rp.color_ramp.elements[0].color = (.34, .20, .13, 1); rp.color_ramp.elements[1].color = (.10, .05, .03, 1); rp.color_ramp.elements[0].position = .3; rp.color_ramp.elements[1].position = .75
    nt.links.new(sp.outputs[0], rp.inputs[0]); nt.links.new(rp.outputs[0], b.inputs["Base Color"]); b.inputs["Roughness"].default_value = .9
    x = y = 0.0; row = 0.0
    for o in ALL:
        w, d = o.dimensions.x, o.dimensions.y
        if x + w > 22:
            x = 0; y -= row + .8; row = 0
        o.location = (x + w / 2, y - d / 2, 0); x += w + .7; row = max(row, d)
    bpy.ops.mesh.primitive_plane_add(size=200, location=(13, -8, 0)); g = bpy.context.object; gm = bpy.data.materials.new("g"); gm.use_nodes = True; gm.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (.30, .15, .08, 1); g.data.materials.append(gm)
    s = bpy.data.lights.new("s", "SUN"); s.energy = 4; s.angle = .006; so = bpy.data.objects.new("s", s); so.rotation_euler = (.75, .35, .6); bpy.context.scene.collection.objects.link(so)
    w = bpy.data.worlds.new("w"); bpy.context.scene.world = w; w.use_nodes = True; w.node_tree.nodes["Background"].inputs[0].default_value = (.55, .38, .26, 1); w.node_tree.nodes["Background"].inputs[1].default_value = .35
    c = bpy.data.cameras.new("c"); co = bpy.data.objects.new("c", c); bpy.context.scene.collection.objects.link(co); bpy.context.scene.camera = co; co.location = (11, y - 13, 15); co.rotation_euler = ((Vector((11, y * .52, 0)) - co.location).to_track_quat("-Z", "Y").to_euler()); c.lens = 34
    sc = bpy.context.scene; sc.render.engine = "CYCLES"; sc.cycles.device = "CPU"; sc.cycles.samples = 24; sc.cycles.use_denoising = False; sc.render.resolution_x, sc.render.resolution_y = 1600, 1000; sc.view_settings.view_transform = "AgX"
    sc.render.filepath = os.environ.get("ROCK_PNG", "C:/Users/jiang/AppData/Local/Temp/rocks.png"); bpy.ops.render.render(write_still=True)
else:
    for o in ALL:
        bpy.ops.object.select_all(action="DESELECT"); o.select_set(True); bpy.context.view_layer.objects.active = o
        bpy.ops.export_scene.fbx(filepath="%s/%s.fbx" % (OUT, o.name), use_selection=True, object_types={"MESH"}, mesh_smooth_type="FACE", add_leaf_bones=False, bake_anim=False, colors_type="LINEAR")
# the pebbles from above, from eight sides, for the ground (Tools/mars_ground.py)
from mathutils.bvhtree import BVHTree
st = []
for o in ALL:
    if "pebble" in o.name:
        t = BVHTree.FromObject(o, bpy.context.evaluated_depsgraph_get()); R = max(o.dimensions.x, o.dimensions.y) * 0.55
        a = np.zeros((96, 96), np.float32)
        for y in range(96):
            for x in range(96):
                h = t.ray_cast(Vector(((x / 95 * 2 - 1) * R, (y / 95 * 2 - 1) * R, 1)), Vector((0, 0, -1)))[0]
                a[y, x] = max(0.0, h.z) / R if h else 0
        st.append(a)
if st and not ONLY:
    np.save(OUT + "/pebbles.npy", np.stack(st))
print("ROCKS OK", len(ALL))
