# Run by earthship_export.py inside its namespace: the mole-man's cockpit (parts cabin, eyepane, door, doorwheel, seat,
# helm), the Warren and the salvage. Ship coordinates, metres, +X forward.
random.seed(9)
DENSITY = 4.2   # close to the eye: finer grain, calmer paint
CM = dict(hull=metal("c_hull", (0.40, 0.385, 0.325), 0.02, 0.62, 0.0), ochre=metal("c_ochre", (0.40, 0.385, 0.325), 0.04, 0.62, 0.0), red=metal("c_red", (0.24, 0.045, 0.03), 0.04, 0.55, 0.0),
          teal=metal("c_teal", (0.115, 0.145, 0.125), 0.05, 0.62, 0.0), dark=metal("c_dark", (0.045, 0.048, 0.045), 0.05, 0.62, 0.0), steel=metal("c_steel", (0.34, 0.33, 0.285), 0.05, 0.60, 0.0),
          claw=metal("c_claw", (0.30, 0.27, 0.23), 0.1, 0.4, 1.0), brass=metal("c_brass", (0.145, 0.105, 0.050), 0.06, 0.50, 0.9))
DENSITY = 1.0
SHIP_M = dict(M)
M.update(CM)
M["glassy"] = plain("glassy", (0.02, 0.03, 0.03), 0.05)
M["led_r"] = plain("led_r", (0.3, 0.02, 0.01), 0.3, 0, (1, 0.1, 0.04), 6)
M["led_g"] = plain("led_g", (0.02, 0.3, 0.05), 0.3, 0, (0.15, 1, 0.3), 6)
M["paper"] = plain("paper", (0.52, 0.44, 0.31), 0.95)
M["bone"] = plain("bone", (0.55, 0.49, 0.38), 0.6)
M["skin"] = plain("skin", (0.22, 0.13, 0.07), 0.55)
CY, R, X0, X1 = 2.45, 1.46, -5.885, 4.35
_tube, _ring, _cyl, _ball = tube, ring, cyl, ball


def tube(p, r, m, seg=10, parent=SHIP, flat=1.0):   # everything rounder than on the hull
    o = _tube(p, r, m, max(16, seg), parent, flat)
    return o


def ring(p, d, R_, r, m, parent=SHIP, seg=36):
    n, k = max(72, seg), 18
    v, f = [], []
    for i in range(n):
        a = 2 * math.pi * i / n
        for j in range(k):
            b = 2 * math.pi * j / k
            v.append(((R_ + r * math.cos(b)) * math.cos(a), (R_ + r * math.cos(b)) * math.sin(a), r * math.sin(b)))
    for i in range(n):
        for j in range(k):
            f.append((i * k + j, ((i + 1) % n) * k + j, ((i + 1) % n) * k + (j + 1) % k, i * k + (j + 1) % k))
    mm = at(p, d)
    return obj("ring", [mm @ Vector(q) for q in v], f, m, parent)


def cyl(a, b, r, m, r2=None, seg=20, parent=SHIP, bevel=0.0):
    return _cyl(a, b, r, m, r2, max(32, seg), parent, bevel or min(0.006, r * 0.18))


def ball(p, r, m, s=(1, 1, 1), parent=SHIP, sub=3):
    return _ball(p, r, m, s, parent, max(4, sub))


_box = box


def box(p, size, mat, rot=(0, 0, 0), bevel=0.02, parent=SHIP):
    o = _box(p, size, mat, rot, bevel, parent)
    if mat in ("leather", "cloth", "canvas"):   # padding: round and soft
        for m_ in o.modifiers:
            if m_.type == "BEVEL":
                m_.width, m_.segments, m_.limit_method = min(size) * 0.46, 7, "NONE"
        for q_ in o.data.polygons:
            q_.use_smooth = True
    return o


def smooth(pts, n=6):
    """Catmull-Rom through the points."""
    pts = [Vector(p) for p in pts]
    q = [pts[0] * 2 - pts[1]] + pts + [pts[-1] * 2 - pts[-2]]
    out = []
    for i in range(1, len(q) - 2):
        for k in range(n):
            t = k / n
            a, b, c, d = q[i - 1], q[i], q[i + 1], q[i + 2]
            out.append(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    return out + [pts[-1]]


def hose(pts, r, m, n=6, seg=14):
    return tube(smooth(pts, n), r, m, seg)


def knurl(p, d, r, h, m):
    d = Vector(d).normalized()
    cyl(p, Vector(p) + d * h, r, m)
    q = d.orthogonal().normalized()
    t = d.cross(q)
    for k in range(18):
        a = k * math.pi / 9
        c = Vector(p) + (q * math.cos(a) + t * math.sin(a)) * r + d * h * 0.5
        bm_obj("kn", lambda b: bmesh.ops.create_cube(b, size=1), m, at(c, d, (r * 0.13, r * 0.13, h * 0.85)), SHIP, 0.001)


def cs(x, a, off=0.0):
    r = R * (1.0 if x < 2.4 else 1.0 - 0.30 * ((x - 2.4) / (X1 - 2.4)) ** 1.5)
    if x < -3.4:
        r -= 0.30 * ((-3.4 - x) / 2.6) ** 1.2
    r += off
    return Vector((x, math.cos(a) * r, CY + max(math.sin(a) * r, -1.092)))


def rr(x):
    r = R * (1.0 if x < 2.4 else 1.0 - 0.30 * ((x - 2.4) / (X1 - 2.4)) ** 1.5)
    return r - (0.30 * ((-3.4 - x) / 2.6) ** 1.2 if x < -3.4 else 0.0)


def foot_at(x, a, down=1.052):
    """The angle, stopped where the wall meets the floor."""
    q = math.asin(min(1.0, down / rr(x)))
    if math.sin(a) < -math.sin(q):
        return (2 * math.pi - q if a > math.pi else -q) if math.cos(a) > 0 else math.pi + q
    return a


def span(x, a0, a1):
    """A plate's two edges, the lower one tucked into the floor."""
    f0, f1 = foot_at(x, a0, 1.08), foot_at(x, a1, 1.08)
    if f1 - f0 < 0.04:
        if f0 != a0:
            f0 = f1 - 0.04
        else:
            f1 = f0 + 0.04
    return f0, f1


def half(x, down=1.052):
    """Half the floor's width."""
    return math.sqrt(max(0.10, rr(x) ** 2 - down ** 2))


def strip(y0, y1, z0, z1, mat, xa, xb, n=60):
    """A floor strip between two outlines y(x)."""
    v, f = [], []
    for i in range(n + 1):
        x = xa + (xb - xa) * i / n
        v += [Vector((x, y0(x), z0)), Vector((x, y1(x), z0)), Vector((x, y1(x), z1)), Vector((x, y0(x), z1))]
    for i in range(n):
        f += [(4 * i + k, 4 * i + (k + 1) % 4, 4 * i + 4 + (k + 1) % 4, 4 * i + 4 + k) for k in range(4)]
    f += [(3, 2, 1, 0), (4 * n, 4 * n + 1, 4 * n + 2, 4 * n + 3)]
    return obj("strip", v, f, mat, smooth=False)


def inward(p):
    return (Vector((0, 0, CY + 0.1)) - Vector((0, p.y, p.z))).normalized()


# ---- shell: overlapping inner plates, ribs of bone-like castings ----------------------------------------------------------
NB = 36
for k in range(NB):
    xa, xb = X0 + (X1 - X0) * k / NB, X0 + (X1 - X0) * (k + 1) / NB
    n = 22
    for j in range(n):
        a0, a1 = 2 * math.pi * (j + 0.02 + 0.5 * (k % 2)) / n, 2 * math.pi * (j + 0.98 + 0.5 * (k % 2)) / n
        am = (a0 + a1) / 2
        if abs(foot_at((xa + xb) / 2, a0, 1.08) - foot_at((xa + xb) / 2, a1, 1.08)) < 0.035 or (k in (26, 30) and abs(math.sin(am) - 0.22) < 0.2 and abs(math.cos(am)) > 0.5):
            continue
        nu, nv = 6, 8
        v, f = [], []
        lift = random.uniform(-0.002, 0.004)
        for iu in range(nu + 1):
            for iv in range(nv + 1):
                u, w = iu / nu, iv / nv
                dish = 0.012 * (1 - (2 * u - 1) ** 4) * (1 - (2 * w - 1) ** 4)
                f0, f1 = span(xa + (xb - xa) * u, a0, a1)
                v.append(cs(xa + (xb - xa) * (0.015 + 0.97 * u), f0 + (f1 - f0) * w, dish + lift))
        for iu in range(nu):
            for iv in range(nv):
                p = iu * (nv + 1) + iv
                f.append((p, p + 1, p + nv + 2, p + nv + 1))
        q = random.random()
        obj("pl", v, f, "hull" if math.sin(am) > -0.24 else "teal", solid=0.022, bevel=0.005)
        for u in (0.07, 0.93):
            for w in (0.08, 0.36, 0.64, 0.92):
                if foot_at(xa + (xb - xa) * u, a0 + (a1 - a0) * w, 1.03) != a0 + (a1 - a0) * w:
                    continue
                p = cs(xa + (xb - xa) * u, a0 + (a1 - a0) * w, 0.004)
                bolt(p, inward(p), 0.0095)
GC, GR = Vector((0.65, -1.44, CY + 0.22)), 0.40      # the globe in the wall


def rib_end(p, d):
    """Where a rib stops at the drum: a shoe on the drum, a fork on the shoe, the rib's eye in the fork, a pin through all three."""
    F = Fr(p, d, inward(p))
    G = Fr(p, Vector((p.x - GC.x, 0, p.z - GC.z)), inward(p))      # square to the drum
    fbox(G, -0.015, 0.034, -0.100, 0.100, -0.105, 0.048, "dark", bevel=0.004)
    for e1 in (-1, 1):
        for e2 in (-0.078, 0.030):
            bolt(G(0.036, e1 * 0.084, e2), G.x, 0.010)
    for e1 in (-1, 1):
        fbox(F, (0.034 - e1 * 0.050 * F.y.dot(G.x)) / F.x.dot(G.x) - 0.014, 0.120, e1 * 0.050 - 0.013, e1 * 0.050 + 0.013, -0.045, 0.045, "dark", bevel=0.005)
    fcyl(F, (0.082, -0.034, 0), (0.082, 0.034, 0), 0.044, "steel", seg=40)
    fbox(F, 0.082, 0.175, -0.034, 0.034, -0.036, 0.036, "steel", bevel=0.004)
    pin(F, 0.082, 0, 0.018, 0.066)
    fcyl(F, (0.165, 0, 0), (0.215, 0, 0), 0.062, "dark", seg=40, bevel=0.004)
    fcyl(F, (0.150, 0, 0), (0.168, 0, 0), 0.056, "brass", seg=40)


for k in range(19):
    x = X0 + 0.16 + (X1 - X0 - 0.20) * k / 18
    for s in (1, -1):
        te = (math.pi / 2 + math.asin(min(1.0, 1.06 / rr(x)))) / 40
        pts = [cs(x + 0.012 * math.sin(t * 0.25), math.pi / 2 - s * t * te, -0.038) for t in range(0, 41)]
        gap = math.hypot(x - GC.x, 0) < 0.54 and s < 0
        cut_ = lambda q: gap and math.hypot(q.x - GC.x, q.z - GC.z) < 0.545 + 0.19
        if gap:
            up_ = [t for t in range(41) if not cut_(pts[t]) and pts[t].z > GC.z]
            dn_ = [t for t in range(41) if not cut_(pts[t]) and pts[t].z < GC.z]
            for run in (up_, dn_[::-1]):
                a_, b_ = pts[run[-1]], pts[run[-1] + (1 if run is up_ else -1)]
                lo, hi = 0.0, 1.0      # where the drum's skin is, along the rib
                full = [pts[run[-1]] ] + [pts[t] for t in (range(run[-1] + 1, 41) if run is up_ else range(run[-1] - 1, -1, -1))]
                at_ = next(i for i in range(1, len(full)) if math.hypot(full[i].x - GC.x, full[i].z - GC.z) < 0.545)
                for _ in range(24):
                    m_ = (lo + hi) / 2
                    q_ = full[at_ - 1].lerp(full[at_], m_)
                    if math.hypot(q_.x - GC.x, q_.z - GC.z) < 0.545:
                        hi = m_
                    else:
                        lo = m_
                e_ = full[at_ - 1].lerp(full[at_], lo)
                d_ = (a_ - e_).normalized()
                tube([pts[t] for t in run] + [e_ + d_ * 0.17], [0.036 + 0.0004 * t for t in run] + [0.036 + 0.0004 * run[-1]], "steel", 16)
                rib_end(e_, d_)
        else:
            tube(pts, [0.036 + 0.0004 * t for t in range(0, 41)], "steel", 16)
        for t in range(2, 38, 4):
            p = cs(x, math.pi / 2 - s * t * te, -0.072 - 0.0004 * t)
            if cut_(p):
                continue
            bolt(p, inward(p), 0.013)
        if not cut_(cs(x, math.pi / 2 - s * 1.2, -0.038)):
            ring(cs(x, math.pi / 2 - s * 1.2, -0.038), (0, math.cos(1.2) * -s, 1), 0.046, 0.008, "brass")
        fp_, fq_ = pts[40], pts[37]
        fd_ = (fq_ - fp_).normalized()
        cyl(fp_, fp_ + fd_ * 0.13, 0.068, "dark", r2=0.060)
        cyl(fp_ + fd_ * 0.11, fp_ + fd_ * 0.14, 0.064, "brass", seg=40)
        fbox(Fr((fp_.x, fp_.y - s * 0.02, CY - 1.055), (1, 0, 0), (0, 0, 1)), -0.095, 0.095, -0.085, 0.085, -0.02, 0.024, "dark", bevel=0.004)
        for e1 in (-1, 1):
            for e2 in (-1, 1):
                bolt((fp_.x + e1 * 0.075, fp_.y - s * 0.02 + e2 * 0.066, CY - 1.028), (0, 0, 1), 0.010)
for i in range(22):   # the spine: vertebrae with a bundle of nerves
    p = cs(X0 + 0.12 + 0.47 * i, math.pi / 2, -0.075)
    cyl(p + Vector((-0.085, 0, 0)), p + Vector((0.085, 0, 0)), 0.072, "steel")
    ring(p + Vector((0.11, 0, 0)), (1, 0, 0), 0.06, 0.014, "rubber")
    for s in (1, -1):
        tube([p + Vector((0, s * 0.05, 0)), p + Vector((-0.02, s * 0.12, -0.012)), p + Vector((-0.05, s * 0.19, -0.045))], [0.030, 0.022, 0.010], "steel")
    tube([p + Vector((0, 0, -0.05)), p + Vector((-0.03, 0, -0.10)), p + Vector((-0.06, 0, -0.135))], [0.026, 0.018, 0.006], "steel")
for k in range(4):
    y = -0.08 + 0.05 * k
    hose([Vector((X0 + 0.3 * i, y + 0.012 * math.sin(i * 1.7 + k), CY + R - 0.17 - 0.30 * (max(0.0, -3.4 - X0 - 0.3 * i) / 2.6) ** 1.2 - 0.012 * abs(k - 3) - 0.016 * math.sin(i * 1.1 + k * 2))) for i in range(34)], 0.0085 + 0.003 * (k % 3), "rubber")
# floor: studded rubber mat, a painted kerb each side
FW, KW, MW = lambda x: min(1.03, half(x) + 0.01), lambda x: min(0.82, half(x) - 0.015), lambda x: min(0.765, half(x) - 0.07)
strip(lambda x: -FW(x), FW, CY - 1.10, CY - 1.05, "dark", X0, 4.2)
strip(lambda x: -MW(x), MW, CY - 1.07, CY - 1.027, "rubber", X0, 4.0)
for i in range(82):
    for j in range(13):
        if (i + j) % 2 == 0:
            p = Vector((X0 + 0.10 + 0.12 * i, (j - 6) * 0.115, CY - 1.026))
            if abs(p.y) > MW(p.x) - 0.04 or p.x > 3.95 or (p.x - (X1 - 1.72)) ** 2 + p.y ** 2 < 0.22 ** 2:
                continue
            bm_obj("stud", lambda b: bmesh.ops.create_cone(b, cap_ends=True, segments=10, radius1=0.020, radius2=0.015, depth=0.007), "rubber", at(p, (0, 0, 1)))
for s in (1, -1):
    strip(lambda x: s * (KW(x) - 0.06 if s > 0 else KW(x)), lambda x: s * (KW(x) if s > 0 else KW(x) - 0.06), CY - 1.06, CY - 0.99, "teal", X0, 4.0)

# ---- the round eye ----------------------------------------------------------------------------------------------------------
EX, EZ, ER = X1, CY + 0.08, 0.95
for r, w, dx, m in ((ER, 0.060, 0.0, "brass"), (ER + 0.075, 0.045, -0.035, "dark"), (ER + 0.145, 0.05, -0.02, "steel"), (ER - 0.055, 0.018, -0.045, "rubber"), (ER + 0.21, 0.03, -0.06, "dark")):
    ring((EX + dx, 0, EZ), (1, 0, 0), r, w, m, seg=180)
for k in range(60):
    a = k * math.pi / 30
    c = Vector((EX - 0.075, (ER + 0.145) * math.cos(a), EZ + (ER + 0.145) * math.sin(a)))
    cyl(c, c + Vector((-0.022, 0, 0)), 0.019, "steel", seg=6)
    cyl(c + Vector((-0.02, 0, 0)), c + Vector((-0.034, 0, 0)), 0.009, "brass")
for k in range(12):   # clamps round the rim
    a = k * math.pi / 6 + 0.13
    d = Vector((0, math.cos(a), math.sin(a)))
    c = Vector((EX - 0.07, 0, EZ)) + d * (ER + 0.01)
    box(c, (0.07, 0.085, 0.15), "dark", (a - math.pi / 2, 0, 0), 0.012)
    cyl(c + Vector((-0.03, 0, 0)), c + Vector((-0.075, 0, 0)), 0.020, "brass", seg=6)
# bulkhead between eye and shell
v, f = [], []
for i in range(97):
    a = 2 * math.pi * i / 96
    for j in range(6):
        t = j / 5
        o = cs(X1 - 0.12, a, 0.05)
        i_ = Vector((EX - 0.03, (ER + 0.17) * math.cos(a), EZ + (ER + 0.17) * math.sin(a)))
        v.append(i_.lerp(o, t) + Vector((-0.05 * math.sin(t * math.pi), 0, 0)))
for i in range(96):
    for j in range(5):
        f.append((i * 6 + j, (i + 1) * 6 + j, (i + 1) * 6 + j + 1, i * 6 + j + 1))
obj("bulk", v, f, "hull", solid=0.02)
for s in (1, -1):   # eyelids: five lames each, folded back, with their levators
    for k in range(5):
        pts = [Vector((EX - 0.10 - 0.016 * k, math.cos(t) * (ER + 0.06), EZ + s * (ER * 0.80 + 0.05 * k + math.sin(t) * 0.22 - 0.04))) for t in [math.pi * i / 40 for i in range(41)]]
        tube(pts, [0.008 + 0.030 * math.sin(math.pi * i / 40) for i in range(41)], ("hull", "dark", "teal", "dark", "hull")[k], 16, flat=0.6)
    for y in (-0.42, 0.42):
        a, b = Vector((EX - 0.22, y, EZ + s * 1.12)), Vector((EX - 0.14, y * 0.9, EZ + s * 0.86))
        cyl(a, a.lerp(b, 0.6), 0.022, "brass")
        cyl(a.lerp(b, 0.55), b, 0.011, "chrome")
for k in range(3):   # the veins that carry sight, three, thin, branching
    a = math.pi / 2 + k * 2 * math.pi / 3
    dd = lambda q, t: Vector((EX - 0.035, t * math.cos(q), EZ + t * math.sin(q)))
    hose([dd(a + 0.10, 0.97), dd(a + 0.05, 0.72), dd(a - 0.03, 0.46), dd(a, 0.24)], 0.0085, "brass")
    for e in (-1, 1):
        hose([dd(a + 0.02, 0.62), dd(a + e * 0.16, 0.78), dd(a + e * 0.20, 0.96)], 0.0045, "brass")
ring((EX - 0.035, 0, EZ), (1, 0, 0), 0.235, 0.007, "brass", seg=120)
flush("cabin")
bm_obj("eyepane", lambda b: bmesh.ops.create_cone(b, cap_ends=True, segments=128, radius1=ER - 0.063, radius2=ER - 0.063, depth=0.012), "glassy", at((EX + 0.01, 0, EZ), (1, 0, 0)))
PIVOT["eyepane"] = (EX + 0.01, 0, EZ)
flush("eyepane")

# ---- console ------------------------------------------------------------------------------------------------------------------
def dial(p, d, r, marks=24):
    p, d = Vector(p), Vector(d).normalized()
    q = d.orthogonal().normalized()
    if abs(q.x) > 0.8:
        q = d.cross(Vector((1, 0, 0))).normalized()
    t = d.cross(q)
    cyl(p - d * 0.07, p + d * 0.012, r * 1.06, "dark")
    bm_obj("face", lambda b: bmesh.ops.create_cone(b, cap_ends=True, segments=64, radius1=r * 0.93, radius2=r * 0.93, depth=0.004), "dial", at(p + d * 0.013, d))
    ring(p + d * 0.016, d, r * 1.0, r * 0.11, "brass", seg=96)
    for k in range(marks + 1):
        a = 0.9 + k * (2 * math.pi - 1.8) / marks
        big = k % 4 == 0
        e = q * math.cos(a) + t * math.sin(a)
        bm_obj("tk", lambda b: bmesh.ops.create_cube(b, size=1), "rubber", at(p + d * 0.0155 + e * r * (0.76 if big else 0.80), e, (r * 0.018, r * 0.018, r * (0.17 if big else 0.09))))
    a = random.uniform(1.6, 4.4)
    e = q * math.cos(a) + t * math.sin(a)
    tube([p + d * 0.022 - e * r * 0.2, p + d * 0.022, p + d * 0.022 + e * r * 0.72], [r * 0.03, r * 0.03, r * 0.008], "red")
    cyl(p + d * 0.014, p + d * 0.030, r * 0.085, "brass")
    for k in range(6):
        a = k * math.pi / 3
        bolt(p + d * 0.018 + (q * math.cos(a) + t * math.sin(a)) * r * 1.17, d, r * 0.045)
    hose([p - d * 0.07, p - d * 0.15 + Vector((0.03, 0, -0.04)), Vector((EX - 0.22, p.y * 1.02, CY - 0.80)), Vector((EX - 0.2, p.y * 1.0, CY - 1.02))], r * 0.12, random.choice(["brass", "rubber", "steel"]))


UP = Vector((-0.80, 0, 0.60))
DN = Vector((-0.60, 0, -0.80))      # down the face of a panel


def cons(y, d, h=0.0):
    """A spot on the console: across, down its face from the middle, above it."""
    a = y / 0.97
    return Vector((EX - 0.48 - 0.16 * (1 - abs(a) / 1.12) ** 2, y, CY - 0.63 + 0.09 * abs(a) ** 2)) + DN * d + UP * (0.0275 + h)


for i in range(13):   # a curved desk of segments, like a jaw
    a = -1.12 + 2.24 * i / 12
    c = Vector((EX - 0.48 - 0.16 * (1 - abs(a) / 1.12) ** 2, a * 0.97, CY - 0.63 + 0.09 * abs(a) ** 2))
    box(c, (0.40, 0.172, 0.055), "hull" if i % 3 else "dark", (0, -0.9273, 0), 0.012)
    box(c + Vector((0.10, 0, -0.20)), (0.22, 0.165, 0.36), "dark" if i % 2 else "hull", (0, 0.08, -a * 0.12), 0.012)
    for sx in (-0.17, 0.17):
        bolt(c + DN * sx + Vector((0, 0.065, 0)) + UP * 0.031, UP, 0.008)
        bolt(c + DN * sx + Vector((0, -0.065, 0)) + UP * 0.031, UP, 0.008)
for k in range(26):   # toggles with guards and lamps
    y = -1.0 + 0.08 * k
    if y < 0.16 or abs(y - 0.44) < 0.10:      # the right of the desk is kept free
        continue
    p = cons(y, 0.125)
    cyl(p - UP * 0.01, p + UP * 0.014, 0.011, "brass", seg=6)
    e = (UP + Vector((0.35 * random.choice((-1, 1)), 0, 0.2))).normalized()
    cyl(p + UP * 0.01, p + UP * 0.01 + e * 0.032, 0.0038, "steel", r2=0.006)
    if k % 3 == 0:
        cyl(p - DN * 0.028 - UP * 0.004, p - DN * 0.028 + UP * 0.012, 0.008, random.choice(["led_r", "led_g", "warm"]))
        ring(p - DN * 0.028 + UP * 0.004, UP, 0.0105, 0.003, "brass")
    if k % 5 == 2:
        tube(smooth([p + Vector((0, -0.016, 0)), p + UP * 0.05 + Vector((0, -0.016, 0)), p + UP * 0.05 + Vector((0, 0.016, 0)), p + Vector((0, 0.016, 0))], 5), 0.0028, "red")
for k in range(9):   # rotary valves along the lip
    y = -0.96 + 0.24 * k
    if y < 0.2 or abs(y - 0.44) < 0.10:
        continue
    knurl(cons(y, 0.165, -0.004), UP, 0.020, 0.026, random.choice(["brass", "dark", "red"]))


def pod(c, r, back, deep):
    """A round housing on the desk, its mouth turned to whoever sits there; on a bracket bolted to the desk."""
    c = Vector(c)
    d = (Vector((2.92, 0, 2.72)) - c).normalized()
    F = Fr(c, (0, -1, 0), d)      # x to the right, y up, z out of the mouth
    if deep:
        cyl(c - d * back, c + d * 0.004, r + 0.030, "dark", seg=96, bevel=0.006)
        CUT["cabin"] += [(c - d * deep, c + d * 0.30, r, r)]
    else:      # a face, not a hole
        cyl(c - d * back, c - d * 0.018, r + 0.030, "dark", seg=96, bevel=0.006)
        flange(c - d * 0.022, d, r, r + 0.030, 0.026, 0, "dark")
    flange(c - d * 0.002, d, r + 0.004, r + 0.028, 0.016, 12, "brass", 0.0065)
    ring(c + d * 0.014, d, r + 0.010, 0.007, "steel", seg=120)
    cyl(c - d * (back + 0.02), c - d * (back - 0.005), r * 0.55, "steel", seg=48, bevel=0.004)
    return c, d, F


CUT["cabin"] = []
# the globe in the middle of the desk
HR = 0.165
HG, HD, HF = pod((3.86, 0, CY - 0.385), HR + 0.006, 0.200, 0.180)
for e in (-1, 1):
    fbox(Fr((3.865, e * 0.085, CY - 0.555), (0, 0, 1), (0, 1, 0)), -0.10, 0.09, -0.045, 0.045, -0.014, 0.014, "dark", bevel=0.004)
    for q in (-0.028, 0.028):
        bolt((3.865 + q, e * 0.100, CY - 0.535), (0, e, 0), 0.008)
        bolt((3.865 + q, e * 0.100, CY - 0.590), (0, e, 0), 0.008)
box((3.86, 0, CY - 0.585), (0.13, 0.24, 0.10), "dark", (0, 0, 0), 0.010)
# on the left, how deep
DR = 0.125
DG, DD, DF = pod((3.76, 0.45, CY - 0.365), DR, 0.105, 0)
bm_obj("face", lambda b: bmesh.ops.create_cone(b, cap_ends=True, segments=96, radius1=DR + 0.004, radius2=DR + 0.004, depth=0.006), "dial", at(DG - DD * 0.0185, DD))
for k in range(31):
    a = math.radians(-130 + 260 * k / 30)
    up_ = (Vector((0, 0, 1)) - DD * DD.z).normalized()
    e = up_ * math.cos(a) + DD.cross(up_) * -math.sin(a)
    big = k % 5 == 0
    G = Fr(DG - DD * 0.0140 + e * DR * (0.80 if big else 0.86), e, DD)
    fbox(G, 0.0, DR * (0.16 if big else 0.10), -DR * (0.016 if big else 0.009), DR * (0.016 if big else 0.009), -0.004, 0.0018, "rubber", bevel=0.0)
fbox(Fr((3.805, 0.45, CY - 0.545), (0, 0, 1), (0, 1, 0)), -0.09, 0.09, -0.05, 0.05, -0.060, 0.060, "dark", bevel=0.006)
for e in (-1, 1):
    for q in (-0.028, 0.028):
        bolt((3.805 + q, 0.45 + e * 0.062, CY - 0.560), (0, e, 0), 0.008)
hose([DG - DD * 0.10, DG - DD * 0.15 + Vector((0.02, 0.05, -0.02)), (3.95, 0.56, CY - 0.60), (4.02, 0.60, CY - 0.80), (4.05, 0.60, CY - 1.02)], 0.012, "brass")
EXTRA_INL.append("const FVector DepthAt(%.4f, %.4f, %.4f), DepthN(%.4f, %.4f, %.4f); const float DepthR = %.4ff;" % (*DG, *DD, DR))
EXTRA_INL.append("const FVector DeskN(%.4f, %.4f, %.4f);" % tuple(HD))
flush("cabin")
# helm: a yoke like two thumb bones
hp = Vector((EX - 0.92, 0, CY - 0.44))
hd = Vector((-0.88, 0, 0.47)).normalized()
hu = Vector((0.47, 0, 0.88)).normalized()
cd_ = (hp - Vector((EX - 0.46, 0, CY - 0.70))).normalized()
cyl(Vector((EX - 0.46, 0, CY - 0.70)), hp - cd_ * 0.03, 0.032, "steel")
cyl(hp - cd_ * 0.11, hp - cd_ * 0.018, 0.034, "dark", r2=0.062, seg=48)
ring(hp - cd_ * 0.12, cd_, 0.036, 0.010, "brass")
CUT["cabin"] += [(hp, hp, 0.055, 0.055)]
pb_ = cons(0, 0.05)
flange(pb_ - cd_ * 0.01, UP, 0.030, 0.085, 0.016, 8, "dark", 0.007)
flush("cabin")
ball(hp, 0.050, "steel", sub=4)
cyl(hp + hd * 0.005, hp + hd * 0.06, 0.030, "steel")
cyl(hp + hd * 0.045, hp + hd * 0.07, 0.058, "dark")
cyl(hp + hd * 0.065, hp + hd * 0.077, 0.036, "brass")
for s in (1, -1):
    Y = Vector((0, s, 0))
    hose([hp + hd * 0.055, hp + hd * 0.05 + Y * 0.09 + hu * 0.005, hp + Y * 0.18 + hu * 0.035, hp + Y * 0.235 + hu * 0.10], 0.015, "steel", 8)
    hose([hp + Y * 0.232 + hu * 0.02, hp + Y * 0.242 + hu * 0.09, hp + Y * 0.232 + hu * 0.17, hp + Y * 0.200 + hu * 0.225], [0.0] * 0 or 0.0225, "leather", 8)
    for k in range(9):
        ring(hp + Y * (0.236 + 0.005 * math.sin(k * 0.4)) + hu * (0.04 + 0.018 * k), hu, 0.0225, 0.003, "cloth")
    ball(hp + Y * 0.200 + hu * 0.23, 0.017, "brass")
    cyl(hp + Y * 0.222 + hu * 0.20 + hd * 0.012, hp + Y * 0.222 + hu * 0.20 + hd * 0.030, 0.009, "red")
    hose([hp + Y * 0.2 + hu * 0.05, hp + Y * 0.13 + hu * -0.01 + hd * 0.05, hp + hd * 0.06 + Y * 0.04], 0.005, "rubber")
PIVOT["helm"] = tuple(hp)
flush("helm")
for s in (1, -1):   # arm-levers, with linkages running into the wall: these are the mole's hands
    b = Vector((EX - 1.22, s * 0.52, CY - 1.03))
    box(b + Vector((0, 0, 0.11)), (0.42, 0.17, 0.22), "hull", bevel=0.025)
    fbox(Fr(b, (1, 0, 0), (0, 0, 1)), -0.26, 0.26, -0.135, 0.135, -0.02, 0.026, "dark", bevel=0.004)
    for e1 in (-0.235, -0.08, 0.08, 0.235):
        for e2 in (-0.112, 0.112):
            bolt(b + Vector((e1, e2, 0.029)), (0, 0, 1), 0.010)
    for q_ in range(6):      # a bellows where the lever comes out
        ring(b + Vector((-0.004 - 0.003 * q_, 0, 0.225 + 0.014 * q_)), (0, 0, 1), 0.052 - 0.006 * q_, 0.009, "rubber")
    for k in range(7):
        box(b + Vector((-0.15 + 0.05 * k, 0, 0.225)), (0.012, 0.12, 0.012), "dark", bevel=0.003)
    for e in (-1, 1):
        cyl(b + Vector((0, e * 0.085, 0.15)), b + Vector((0, e * 0.11, 0.15)), 0.045, "brass")
    hose([b + Vector((0, 0, 0.20)), b + Vector((-0.03, 0, 0.40)), b + Vector((-0.08, -s * 0.01, 0.58)), b + Vector((-0.12, -s * 0.03, 0.72))], 0.014, "steel", 8)
    cyl(b + Vector((-0.115, -s * 0.028, 0.70)), b + Vector((-0.145, -s * 0.04, 0.82)), 0.021, "leather")
    ball(b + Vector((-0.148, -s * 0.041, 0.835)), 0.026, "brass")
    hose([b + Vector((-0.06, 0.03, 0.40)), b + Vector((-0.10, 0.04, 0.56)), b + Vector((-0.11, 0.025, 0.69))], 0.004, "steel")
    hose([b + Vector((0.1, s * 0.09, 0.12)), b + Vector((0.18, s * 0.25, 0.22)), b + Vector((0.22, s * 0.48, 0.42)), b + Vector((0.2, s * 0.72, 0.72))], 0.020, "rubber", 8)
    for p_, q_ in ((b + Vector((0.2, s * 0.72, 0.72)), b + Vector((0.22, s * 0.48, 0.42))), (b + Vector((0.1, s * 0.09, 0.12)), b + Vector((0.18, s * 0.25, 0.22)))):
        d_ = (q_ - p_).normalized()
        cyl(p_ - d_ * 0.02, p_ + d_ * 0.05, 0.032, "brass", seg=6)
        cyl(p_ - d_ * 0.06, p_ - d_ * 0.005, 0.045, "dark")
    for q in (-0.14, 0.14):   # pedals
        pass
    pc = Vector((EX - 0.78, s * 0.16, CY - 0.93))
    box(pc, (0.13, 0.10, 0.02), "dark", (0, 0.7, 0), 0.006)
    for e1 in (-1, 1):
        link(Fr(pc + Vector((0.055, 0, -0.04)), (1, 0, 0), (0, 0, 1)), (0, 0), 0.022, (0.03, -0.08), 0.03, *sorted((e1 * 0.030, e1 * 0.044)), "steel", bevel=0.002)
    cyl(pc + Vector((0.055, -0.052, -0.04)), pc + Vector((0.055, 0.052, -0.04)), 0.010, "brass")
    fbox(Fr(pc + Vector((0.09, 0, -0.10)), (1, 0, 0), (0, 0, 1)), -0.05, 0.05, -0.06, 0.06, -0.02, 0.012, "dark", bevel=0.003)
    for k in range(5):
        box(pc + Vector((-0.04 + 0.02 * k, 0, 0.006 + 0.016 * k)), (0.006, 0.09, 0.008), "rubber", (0, 0.7, 0), 0.002)
    hose([pc, pc + Vector((0.12, 0, -0.02)), pc + Vector((0.3, 0, 0.05))], 0.010, "steel")
flush("cabin")
# seat with harness and the brain-jack above the headrest
sx = EX - 1.72
SC = Vector((sx, 0, CY - 1.04))
cyl(SC + Vector((0, 0, 0.0155)), SC + Vector((0, 0, 0.07)), 0.19, "dark", r2=0.15)
for k in range(8):
    bolt(SC + Vector((0.158 * math.cos(k * 0.7854 + 0.2), 0.158 * math.sin(k * 0.7854 + 0.2), 0.072)), (0, 0, 1), 0.012)
cyl(SC + Vector((0, 0, 0.06)), SC + Vector((0, 0, 0.36)), 0.048, "chrome")
fbox(Fr(SC + Vector((0, 0, 0.36)), (1, 0, 0), (0, 0, 1)), -0.20, 0.20, -0.20, 0.20, 0.0, 0.03, "dark", bevel=0.005)
fbox(Fr(SC + Vector((-0.26, 0, 0.37)), (1, 0, 0), (0, 0, 1)), -0.10, 0.10, -0.275, 0.275, 0.0, 0.03, "dark", bevel=0.005)
for k in (-1, 1):
    for q in (-1, 1):
        bolt(SC + Vector((k * 0.16, q * 0.16, 0.358)), (0, 0, -1), 0.011)
for k in range(6):
    ring(SC + Vector((0, 0, 0.12 + 0.03 * k)), (0, 0, 1), 0.066, 0.013, "rubber")
for i in range(5):
    box(SC + Vector((0.20 - 0.10 * i, 0, 0.415 + 0.012 * abs(i - 2))), (0.098, 0.50, 0.085), "leather", (0, 0.03 * (2 - i), 0), 0.034)
for i in range(7):
    t = i / 6
    box(SC + Vector((-0.28 - 0.14 * t - 0.03 * math.sin(t * 3), 0, 0.50 + 0.70 * t)), (0.085, 0.50 - 0.16 * t * t, 0.112), "leather", (0, -0.20, 0), 0.034)
    for s in (1, -1):
        ball(SC + Vector((-0.232 - 0.14 * t - 0.03 * math.sin(t * 3), s * 0.13, 0.50 + 0.70 * t)), 0.011, "brass")
box(SC + Vector((-0.46, 0, 1.28)), (0.10, 0.27, 0.15), "leather", (0, -0.16, 0), 0.045)
for s in (1, -1):
    hose([SC + Vector((0.10, s * 0.27, 0.40)), SC + Vector((-0.22, s * 0.285, 0.46)), SC + Vector((-0.36, s * 0.27, 0.85)), SC + Vector((-0.48, s * 0.19, 1.24))], 0.017, "steel", 8)
    for p_, w_, d_ in ((Vector((0.10, s * 0.27, 0.40)), 0.06, Vector((1, 0, -0.1))), (Vector((-0.22, s * 0.285, 0.46)), 0.05, Vector((0.9, 0, -0.45))), (Vector((-0.36, s * 0.27, 0.85)), 0.10, Vector((0.35, 0, -0.95))), (Vector((-0.48, s * 0.19, 1.24)), 0.08, Vector((0.3, 0.2 * -s, -0.95)))):
        d_ = d_.normalized()
        cyl(SC + p_ - d_ * 0.025, SC + p_ + d_ * 0.025, 0.027, "dark")      # a clamp, and the lug it is bolted to
        fbox(Fr(SC + p_, (0, -s, 0), d_), 0.0, w_, -0.014, 0.014, -0.018, 0.018, "dark", bevel=0.002)
        cyl(SC + p_ + Vector((0, s * 0.022, 0)), SC + p_ + Vector((0, s * 0.036, 0)), 0.010, "brass", seg=6)
    hose([SC + Vector((-0.18, s * 0.27, 0.62)), SC + Vector((0.02, s * 0.30, 0.66)), SC + Vector((0.18, s * 0.29, 0.64))], 0.024, "leather", 8)
    v, f = [], []
    path = smooth([SC + Vector((-0.40, s * 0.11, 1.12)), SC + Vector((-0.27, s * 0.13, 1.00)), SC + Vector((-0.17, s * 0.15, 0.70)), SC + Vector((-0.10, s * 0.19, 0.48)), SC + Vector((0.10, s * 0.24, 0.45))], 8)
    for p in path:
        v += [p + Vector((0.004, -0.024, 0)), p + Vector((0.004, 0.024, 0))]
    for i in range(len(path) - 1):
        f.append((2 * i, 2 * i + 1, 2 * i + 3, 2 * i + 2))
    obj("strap", v, f, "cloth", solid=0.005)
    box(path[14], (0.012, 0.07, 0.05), "brass", (0, 0.3, 0), 0.006)
# the jack: a crown of contacts on a gimbal; it comes down on the worker's head
jc = SC + Vector((-0.42, 0, 1.56))
ring(jc, (0.2, 0, 1), 0.15, 0.013, "brass")
for k in range(16):
    a = k * math.pi / 8
    e = Vector((math.cos(a), math.sin(a), 0))
    tube(smooth([jc + e * 0.15, jc + e * 0.135 + Vector((0, 0, -0.05)), jc + e * 0.105 + Vector((0, 0, -0.085))], 4), 0.0055, "steel")
    ball(jc + e * 0.103 + Vector((0, 0, -0.088)), 0.008, "cyan")
for k in range(9):
    a = k * 2 * math.pi / 9
    hose([jc + Vector((0.13 * math.cos(a), 0.13 * math.sin(a), 0.01)), jc + Vector((0.07 * math.cos(a), 0.07 * math.sin(a), 0.10)), jc + Vector((-0.10, 0.04 * math.sin(a), 0.16)), jc + Vector((-0.20, 0.03 * math.sin(a), 0.22))], 0.0075, ("rubber", "red", "brass")[k % 3])
hose([SC + Vector((-0.52, 0, 1.18)), SC + Vector((-0.60, 0, 1.45)), jc + Vector((-0.15, 0, 0.03))], 0.016, "steel", 8)
fbox(Fr(SC + Vector((-0.50, 0, 1.18)), (1, 0, 0.2), (0, 0, 1)), -0.045, 0.02, -0.05, 0.05, -0.06, 0.06, "dark", bevel=0.004)
cyl(jc + Vector((-0.175, 0, 0.0)), jc + Vector((-0.13, 0, 0.06)), 0.030, "brass", seg=6)
PIVOT["seat"] = tuple(SC)
flush("seat")

# ---- walls: pipes, valves, lockers, the things of a mole-man ------------------------------------------------------------------------
for s in (1, -1):
    for k, (a, r, m) in enumerate(((1.02, 0.034, "hull"), (1.12, 0.022, "hull"), (1.20, 0.015, "rubber"))):
        A = a if s > 0 else math.pi - a
        hose([cs(X0 + 0.1 + 0.42 * i, A, -0.135 - 0.012 * (k % 2)) for i in range(24)], r, m, 4)
        for i in range(1, 23, 2):
            p = cs(X0 + 0.12 + 0.42 * i, A, -0.135)
            ring(p, (1, 0, 0), r * 1.25, r * 0.28, "dark")
            in_ = inward(p)
            fbox(Fr(p, (1, 0, 0), in_), -0.020, 0.020, -r * 0.6, r * 0.6, -0.16, 0.0, "dark", bevel=0.002)
            fbox(Fr(p, (1, 0, 0), in_), -0.030, 0.030, -r * 1.5 - 0.022, r * 1.5 + 0.022, -0.165, -0.092, "dark", bevel=0.002)
            for e1 in (-1, 1):
                bolt(p - in_ * 0.090 + in_.cross(Vector((1, 0, 0))) * e1 * (r * 1.5 + 0.006), in_, 0.007)
            bolt(p + inward(p) * r * 1.5, inward(p), r * 0.28)
    for i in range(4):
        p = cs(-0.2 + 1.0 * i, 1.02 if s > 0 else math.pi - 1.02, -0.14)
        q = p + Vector((0, -s * 0.06, -0.075))
        cyl(p, q, 0.014, "brass")
        vd_ = (q - p).normalized()
        cyl(p + Vector((-0.07, 0, 0)), p + Vector((0.07, 0, 0)), 0.046, "dark")
        for e1 in (-1, 1):
            flange(p + Vector((e1 * 0.062, 0, 0)), (e1, 0, 0), 0.030, 0.062, 0.012, 6, "brass", 0.007)
        cyl(p, p + vd_ * 0.055, 0.030, "dark", r2=0.022)
        cyl(p + vd_ * 0.050, p + vd_ * 0.068, 0.026, "brass", seg=6)
        cyl(q - vd_ * 0.008, q + vd_ * 0.010, 0.016, "dark", seg=6)
        ring(q, (0, -s * 0.6, -0.8), 0.062, 0.008, "red")
        for j in range(5):
            a = j * 2 * math.pi / 5
            e = Vector((math.cos(a), math.sin(a) * 0.8, -s * 0.0)) * 0.06
            tube([q, q + Vector((e.x, e.y * 0.8, -e.y * s * 0.6))], 0.0055, "red")
    for k in (26, 30):   # side eyes
        x = X0 + (X1 - X0) * (k + 0.5) / NB
        vv, ff = [], []   # the plate they sit in, filling the gap in the lining
        Ac = 0.22 if s > 0 else math.pi - 0.22
        for i_ in range(65):
            b_ = 2 * math.pi * i_ / 64
            for q_, rr_ in enumerate((0.17, 0.30, 0.50)):
                vv.append(cs(x + rr_ * math.cos(b_), Ac + rr_ * math.sin(b_) / R, 0.028 + 0.012 * q_))
        for i_ in range(64):
            for q_ in range(2):
                ff.append((i_ * 3 + q_, (i_ + 1) * 3 + q_, (i_ + 1) * 3 + q_ + 1, i_ * 3 + q_ + 1))
        obj("eyeplate", vv, ff, "hull", solid=0.02)
        A = 0.22 if s > 0 else math.pi - 0.22
        p = cs(x, A, 0.0)
        d = inward(p)
        ring(p + d * 0.01, d, 0.175, 0.030, "brass", seg=96)
        ring(p + d * 0.03, d, 0.215, 0.018, "dark", seg=96)
        bm_obj("sg", lambda b: bmesh.ops.create_cone(b, cap_ends=True, segments=64, radius1=0.17, radius2=0.17, depth=0.01), "glassy", at(p, d))
        q = d.orthogonal().normalized()
        t = d.cross(q)
        for j in range(16):
            bolt(p + d * 0.045 + (q * math.cos(j * 0.3927) + t * math.sin(j * 0.3927)) * 0.215, d, 0.0105)
    for x in (-5.3, -4.0, -2.6, -1.3, 0.0, 1.35, 2.7):   # caged lamps
        p = cs(x, 1.30 if s > 0 else math.pi - 1.30, -0.17)
        cyl(p + Vector((0, 0, 0.025)), p, 0.042, "brass", r2=0.048)
        lw_ = cs(x, 1.30 if s > 0 else math.pi - 1.30, 0.0)
        cyl(p + Vector((0, 0, 0.02)), lw_, 0.020, "dark")
        foot(lw_ + inward(lw_) * 0.012, inward(lw_), 0.062, 0.014, 6, "dark", 0.008)
        ball(p + Vector((0, 0, -0.045)), 0.030, "warm", (1, 1, 1.35))
        for j in range(6):
            c, sn = math.cos(j * 1.0472) * 0.045, math.sin(j * 1.0472) * 0.045
            hose([p + Vector((c, sn, 0)), p + Vector((c * 1.05, sn * 1.05, -0.055)), p + Vector((c * 0.4, sn * 0.4, -0.105)), p + Vector((0, 0, -0.112))], 0.0028, "brass", 4)
        ring(p + Vector((0, 0, -0.055)), (0, 0, 1), 0.047, 0.0028, "brass")
flush("cabin")
# ---- the bay: bare, for whatever is carried in. Rails to lash it to, fold-down benches, the wheel that works the ramp ------------------
for s in (1, -1):   # frame between cabin and bay
    pts = [cs(-1.05, math.pi / 2 - s * t * 0.0590, -0.05) for t in range(0, 41)]
    tube(pts, 0.062, "teal", 16)
# ---- sockets: bolted plates with a bored hole and a bayonet ring; whatever the crew owns is locked into them -------------------
SOCK = []


def socket(p, n, x):
    p, n = Vector(p), Vector(n).normalized()
    F = Fr(p, x, n)
    cyl(p - n * 0.09, p + n * 0.012, 0.185, "dark", seg=64, bevel=0.004)
    for k in range(8):
        a = math.pi * (k + 0.5) / 4
        bolt(F(0.158 * math.cos(a), 0.158 * math.sin(a), 0.016), n, 0.011)
    flange(p + n * 0.006, n, 0.094, 0.128, 0.024, 0, "brass")
    for k in range(3):      # the ramps of the bayonet
        a = 2 * math.pi * k / 3
        G = Fr(p + n * 0.03, F.x * math.cos(a) + F.y * math.sin(a), n)
        fbox(G, 0.100, 0.126, -0.030, 0.030, -0.01, 0.007, "steel", bevel=0.002)
    CUT["cabin"] += [(p - n * 0.055, p + n * 0.2, 0.0935, 0.0935)]
    SOCK.append((p + n * 0.030, F.x.copy(), n.copy()))


for x_ in (-3.6, -2.6, -1.6, -0.4):
    for s in (1, -1):
        socket((x_, s * 0.66, CY - 1.027), (0, 0, 1), (1, 0, 0))
for x_ in (-3.6, -2.6, -1.6, -0.4):
    for s in (1, -1):
        a_ = math.asin(0.42 / rr(x_))
        w_ = cs(x_, a_ if s > 0 else math.pi - a_, 0.0)
        n_ = Vector((0, -s * math.cos(a_), -math.sin(a_))) * -1
        n_ = Vector((0, -s, 0))
        c_ = Vector((x_, s * (rr(x_) * math.cos(a_) - 0.135), CY + 0.42))
        box(c_ + Vector((0, s * 0.075, 0)), (0.46, 0.15, 0.46), "dark", bevel=0.012)      # a bracket across two ribs
        for e1 in (-1, 1):
            for e2 in (-1, 1):
                bolt(c_ + Vector((e1 * 0.20, -s * 0.004, e2 * 0.20)), n_, 0.012)
                cyl(c_ + Vector((e1 * 0.20, s * 0.05, e2 * 0.19)), c_ + Vector((e1 * 0.24, s * 0.22, e2 * 0.22)), 0.018, "steel")
        socket(c_, n_, (s, 0, 0))
# ---- the radar ----------------------------------------------------------------------------------------------------------------
# a globe let into the wall: a drum through it, bored out, a bolted ring round the mouth; the glass sits in the bore
GF, GN = -1.26, Vector((0, 1, 0))
cyl((GC.x, -1.92, GC.z), (GC.x, GF, GC.z), GR + 0.14, "dark", seg=128, bevel=0.010)
flange((GC.x, GF - 0.004, GC.z), GN, GR + 0.034, GR + 0.128, 0.030, 24, "brass", 0.011)
ring((GC.x, GF + 0.026, GC.z), GN, GR + 0.044, 0.012, "steel", seg=128)
CUT["cabin"] += [((GC.x, -1.88, GC.z), (GC.x, -0.80, GC.z), GR + 0.030, GR + 0.030)]
hose([(0.80, GF - 0.02, GC.z - 0.50), (0.82, GF - 0.02, GC.z - 0.64), (0.86, GF - 0.05, GC.z - 0.78), (0.86, -(math.sqrt(rr(0.86) ** 2 - 0.72) + 0.005), CY - 0.85)], 0.017, "rubber", 8)
cyl((0.80, GF - 0.02, GC.z - 0.46), (0.80, GF - 0.02, GC.z - 0.56), 0.030, "brass", seg=6)
EXTRA_INL.append("const FVector GlobeAt[2] = { FVector(%.4f, %.4f, %.4f), FVector(%.4f, %.4f, %.4f) }; const float GlobeR[2] = { %.4ff, %.4ff };" % (*GC, *HG, GR, HR))
EXTRA_INL.append("const FVector Sock[%d][3] = { %s };" % (len(SOCK), ", ".join("{ " + ", ".join("FVector(%.4f, %.4f, %.4f)" % tuple(q) for q in k) + " }" for k in SOCK)))
# the wall at the back of the bay, with the hatch's frame in it
HW, HZ0, HZ1, HC = 0.55, 1.44, 3.28, 0.22


def door_line(a, grow=0.0):
    w, h, c = HW + grow, (HZ1 - HZ0) / 2 + grow, HC + grow
    d = Vector((math.cos(a), math.sin(a)))
    t = min(w / max(1e-6, abs(d.x)), h / max(1e-6, abs(d.y)))
    lo, hi = 0.0, t
    for _ in range(26):
        m_ = (lo + hi) / 2
        p = d * m_
        q = Vector((max(abs(p.x) - (w - c), 0), max(abs(p.y) - (h - c), 0)))
        if q.length > c and q.x > 0 and q.y > 0:
            hi = m_
        else:
            lo = m_
    p = d * lo
    return Vector((0, p.x, (HZ0 + HZ1) / 2 + p.y))


def slab(x0, x1, line_out, line_in, mat, n=128):
    """A closed ring between two outlines, x0..x1 thick (or a solid plate when line_in is None)."""
    v, f = [], []
    if line_in is None:
        for x in (x0, x1):
            v += [line_out(2 * math.pi * k / n) + Vector((x, 0, 0)) for k in range(n)]
        f = [tuple(range(n)), tuple(reversed(range(n, 2 * n)))] + [(k, k + n, (k + 1) % n + n, (k + 1) % n) for k in range(n)]
    else:
        for x, ln in ((x0, line_out), (x1, line_out), (x1, line_in), (x0, line_in)):
            v += [ln(2 * math.pi * k / n) + Vector((x, 0, 0)) for k in range(n)]
        for q in range(4):
            for k in range(n):
                f.append((q * n + k, q * n + (k + 1) % n, ((q + 1) % 4) * n + (k + 1) % n, ((q + 1) % 4) * n + k))
    return obj("slab", v, f, mat)


def wall_line(a):
    p = cs(-5.92, a, 0.015)
    return Vector((0, p.y, max(p.z, CY - 1.06)))


slab(-5.97, -5.90, wall_line, lambda a: door_line(a, 0.02), "hull")
slab(-5.975, -5.885, lambda a: door_line(a, 0.085), lambda a: door_line(a, 0.02), "teal")
for k in range(26):
    p = door_line(2 * math.pi * k / 26, 0.16)
    bolt((-5.90, p.y, p.z), (1, 0, 0), 0.014)
for z in (1.95, 2.80):   # hinge brackets on the wall, clear of the door
    box((-5.875, 0.685, z), (0.06, 0.05, 0.16), "dark", bevel=0.008)
flush("cabin")
# the hatch itself: hinged at (-5.83, +0.60), opens into the bay
M.update(CM)
PIVOT["hatch"] = (-5.83, 0.60, 2.36)
slab(-5.955, -5.895, lambda a: door_line(a, -0.005), None, "teal")          # plug that sits in the frame
slab(-5.897, -5.845, lambda a: door_line(a, -0.012), None, "hull")
slab(-5.848, -5.832, lambda a: door_line(a, -0.03), lambda a: door_line(a, -0.10), "teal")
for z in (1.80, 2.92):
    box((-5.840, 0, z), (0.03, 0.82, 0.07), "teal", bevel=0.010)
for z in (1.95, 2.80):   # hinge straps
    box((-5.838, 0.46, z), (0.026, 0.28, 0.09), "dark", bevel=0.008)
    cyl((-5.825, 0.60, z - 0.07), (-5.825, 0.60, z + 0.07), 0.016, "steel", seg=20)
for k in range(18):
    p = door_line(2 * math.pi * k / 18, -0.065)
    bolt((-5.832, p.y, p.z), (1, 0, 0), 0.011)
cyl((-5.85, 0, 2.36), (-5.815, 0, 2.36), 0.11, "dark", seg=40, bevel=0.006)
flange((-5.848, 0, 2.36), (1, 0, 0), 0.09, 0.165, 0.016, 10, "steel", 0.010)
for z in (1.95, 2.80):
    for y_ in (0.36, 0.42, 0.50):
        for dz_ in (-0.028, 0.028):
            bolt((-5.826, y_, z + dz_), (1, 0, 0), 0.009)
for z in (1.80, 2.92):
    for y_ in (-0.36, -0.22, -0.08, 0.08, 0.22):
        bolt((-5.826, y_, z), (1, 0, 0), 0.010)
cyl((-5.95, 0, 2.36), (-5.985, 0, 2.36), 0.11, "dark", seg=40, bevel=0.006)
flush("hatch")


def wheel(c, d, name):
    c, d = Vector(c), Vector(d).normalized()
    q = Vector((0, 0, 1))
    t = d.cross(q).normalized()
    cyl(c - d * 0.12, c + d * 0.01, 0.026, "steel")
    ring(c, d, 0.185, 0.015, "red", seg=100)
    cyl(c - d * 0.02, c + d * 0.02, 0.045, "dark")
    for k in range(5):
        a = k * 2 * math.pi / 5
        hose([c, c + d * 0.012 + (q * math.cos(a + 0.1) + t * math.sin(a + 0.1)) * 0.09, c + (q * math.cos(a) + t * math.sin(a)) * 0.185], 0.0095, "red")
    PIVOT[name] = tuple(c)
    flush(name)


def wheel_at(c, d, name, reach):
    """A spoked wheel on a short spindle that ends just clear of what it stands on."""
    c, d = Vector(c), Vector(d).normalized()
    q = Vector((0, 0, 1)) if abs(d.z) < 0.9 else Vector((1, 0, 0))
    t = d.cross(q).normalized()
    cyl(c, c + d * (reach + 0.03), 0.026, "steel")
    h = c + d * reach
    cyl(h - d * 0.025, h + d * 0.025, 0.05, "dark", seg=32, bevel=0.005)
    ring(h, d, 0.20, 0.016, "red", seg=100)
    for k in range(5):
        a = k * 2 * math.pi / 5
        e = q * math.cos(a) + t * math.sin(a)
        tube([h + e * 0.03, h + d * 0.012 + e * 0.11, h + e * 0.20], 0.0105, "red", 12)
        cyl(h + e * 0.040, h + e * 0.070 + d * 0.004, 0.017, "dark", seg=6)
        cyl(h + e * 0.165 + d * 0.004, h + e * 0.190 + d * 0.001, 0.0165, "dark")
    cyl(h + d * 0.02, h + d * 0.040, 0.030, "brass", seg=6)
    PIVOT[name] = tuple(c)
    flush(name)


wheel_at((-5.812, 0, 2.36), (1, 0, 0), "rampwheelin", 0.10)
M.update(SHIP_M)
p_ = surf(-5.35, -0.35, 0.0)
n_ = Vector((0, math.cos(-0.35), math.sin(-0.35)))
wheel_at(p_ + n_ * 0.145, n_, "rampwheelout", 0.12)
# One petal of the tail, shut and unwrung, pointing up (the game turns it to the other five places and bends it). A single skin:
# scales, spine, pads and edge rails are all drawn out of the same surface, so nothing can come through anything else.
PL = 2.60


def prof(u):
    return 0.045 + (TR - 0.045) * max(0.0, 1 - u ** 2.0) ** 0.92


US = [0.0, 0.006]
NBAND = 11
for b_ in range(NBAND):
    u0, u1 = 0.03 + 0.95 * b_ / NBAND, 0.03 + 0.95 * (b_ + 1) / NBAND
    US += [u0 + (u1 - u0) * w for w in (0.02, 0.18, 0.40, 0.46, 0.62, 0.84, 0.90, 0.98)]
US += [0.99, 1.0]
PH = [-1.0, -0.985, -0.93, -0.91, -0.80, -0.74, -0.72, -0.60, -0.42, -0.30, -0.28, -0.20, -0.10, -0.08, 0.0, 0.08, 0.10, 0.20, 0.28, 0.30, 0.42, 0.60, 0.72, 0.74, 0.80, 0.91, 0.93, 0.985, 1.0]
M.update(SHIP_M)


def petal(u, t, side):
    R_ = prof(u)
    half = max(math.radians(6), math.radians(30) - 0.010 / R_)
    th = min(0.13, 0.42 * R_)
    b_ = (u - 0.03) / 0.95 * NBAND
    fr = b_ - math.floor(b_) if 0 <= b_ < NBAND else 0.0
    edge = abs(t) > 0.95
    if side > 0:   # armour: bands lifted toward the tail, a spine down the middle, a rail along each edge
        h = 0.0
        if u > 0.15 and not edge:
            lift = 0.030 * min(1, fr / 0.10) * (0.35 + 0.65 * fr) * (1 if fr < 0.95 else 0)
            h = lift + (0.030 if abs(t) < 0.085 else 0) + (0.016 if 0.735 < abs(t) < 0.92 else 0)
        h *= min(1.0, R_ / 0.5) * min(1.0, u / 0.07)
        rr = R_ + h - 0.034 * min(1.0, R_ / 0.5) * min(1.0, u / 0.07)
    else:          # inside: rows of grip pads between two rails
        h = 0.0
        if not edge and 0.05 < u < 0.95:
            pad = (0.15 < fr < 0.42 or 0.60 < fr < 0.86)
            if pad and (0.09 < abs(t) < 0.29 or 0.29 < abs(t) < 0.73):
                h = 0.022
            if 0.79 < abs(t) < 0.915:
                h = 0.026
        rr = R_ - th - h * min(1.0, R_ / 0.5) + 0.0
    a = math.pi / 2 - t * half
    return Vector((TX - PL * u, rr * math.cos(a), TC + rr * math.sin(a)))


v, f, mats = [], [], []
nu, np_ = len(US), len(PH)
for side in (1, -1):
    for u in US:
        for t in PH:
            v.append(petal(u, t, side))
K_ = nu * np_
for i in range(nu - 1):
    for k in range(np_ - 1):
        a, b, c, d = i * np_ + k, i * np_ + k + 1, (i + 1) * np_ + k + 1, (i + 1) * np_ + k
        um, tm = (US[i] + US[i + 1]) / 2, abs(PH[k] + PH[k + 1]) / 2
        bb = (um - 0.03) / 0.95 * NBAND
        fr = bb - math.floor(bb)
        f.append((a, b, c, d))
        mats.append(1 if tm < 0.09 or 0.735 < tm < 0.92 else 2 if fr > 0.86 or um < 0.02 else 3 if int(bb) in (2, 7) and tm < 0.73 else 0)
        f.append((K_ + a, K_ + d, K_ + c, K_ + b))
        pad = 0.05 < um < 0.95 and (0.15 < fr < 0.42 or 0.60 < fr < 0.86) and 0.09 < tm < 0.73
        mats.append(4 if pad else 5 if 0.79 < tm < 0.915 else 2)
for i in range(nu - 1):
    for k, w in ((0, 0), (np_ - 1, 1)):
        a, d = i * np_ + k, (i + 1) * np_ + k
        f.append((a, d, K_ + d, K_ + a) if w == 0 else (a, K_ + a, K_ + d, d))
        mats.append(2)
for k in range(np_ - 1):
    for i, w in ((0, 0), (nu - 1, 1)):
        a, b = i * np_ + k, i * np_ + k + 1
        f.append((a, K_ + a, K_ + b, b) if w == 0 else (a, b, K_ + b, K_ + a))
        mats.append(2)
o_ = obj("petal", v, f, "hull")
for m_ in ("steel", "dark", "ochre", "dark", "teal"):
    o_.data.materials.append(M[m_])
for p_, m_ in zip(o_.data.polygons, mats):
    p_.material_index = m_
PIVOT["petal"] = (TX, 0, TC)
flush("petal")
# its hinge: a shoe bolted to the root of the skin, three knuckles on the collar's pin (frame: origin on the pin, x aft, z out)
v, f = [], []
us_, ph_ = [0.010 + 0.118 * q / 8 for q in range(9)], [math.radians(-24.5 + 49 * q / 28) for q in range(29)]
skin = lambda u: prof(u) - 0.034 * min(1.0, prof(u) / 0.5) * min(1.0, u / 0.07)
loc = lambda u, a, h: Vector((0.02 * 0 - 0.02 + PL * u, (skin(u) + h) * math.sin(a), (skin(u) + h) * math.cos(a) - HR))
for h_ in (0.003, 0.028):
    for u in us_:
        for a in ph_:
            v.append(loc(u, a, h_))
nu_, np2 = len(us_), len(ph_)
B_ = nu_ * np2
for i in range(nu_ - 1):
    for k in range(np2 - 1):
        a, b, c, d = i * np2 + k, i * np2 + k + 1, (i + 1) * np2 + k + 1, (i + 1) * np2 + k
        f += [(a, b, c, d), (B_ + a, B_ + d, B_ + c, B_ + b)]
for i in range(nu_ - 1):
    f += [(i * np2, (i + 1) * np2, B_ + (i + 1) * np2, B_ + i * np2), (i * np2 + np2 - 1, B_ + i * np2 + np2 - 1, B_ + (i + 1) * np2 + np2 - 1, (i + 1) * np2 + np2 - 1)]
for k in range(np2 - 1):
    f += [(k, B_ + k, B_ + k + 1, k + 1), ((nu_ - 1) * np2 + k, (nu_ - 1) * np2 + k + 1, B_ + (nu_ - 1) * np2 + k + 1, B_ + (nu_ - 1) * np2 + k)]
obj("shoe", v, f, "dark", smooth=False)
for a in [math.radians(q) for q in (-22, -17, -5.5, 5.5, 17, 22)]:
    for u in (0.030, 0.085, 0.116):
        e_ = Vector((0, math.sin(a), math.cos(a)))
        bolt(loc(u, a, 0.033), e_, 0.016)
CUT["proot"] = [(Vector((0, -1, 0)), Vector((0, 1, 0)), 0.0345, 0.0345)]
for y0_, y1_ in ((-0.470, -0.210), (-0.150, 0.150), (0.210, 0.470)):
    fcyl(UNIT, (0, y0_, 0), (0, y1_, 0), 0.054, "steel")
    for e_, y_ in ((-1, y0_), (1, y1_)):
        fcyl(UNIT, (0, y_ - e_ * 0.018, 0), (0, y_, 0), 0.050, "brass")
    nw_ = 3
    for q in range(nw_):
        y_ = y0_ + (y1_ - y0_) * (q + 0.5) / nw_
        a = math.asin(y_ / 1.36)
        p_ = loc(0.085, a, 0.016)
        link(UNIT, (0, 0), 0.046, (p_.x, p_.z), 0.010, y_ - 0.016, y_ + 0.016, "dark", bevel=0.003)
PIVOT["proot"] = (0, 0, 0)
flush("proot")
M.update(SHIP_M)
M.update(SHIP_M)
M.update(SHIP_M)

# ---- the Warren: a town dug by people who learned from moles -------------------------------------------------------------------------
random.seed(77)
DENSITY = 0.8


def lathe(c, prof, mat, n=64, wob=0.0, ax=None):
    v, f = [], []
    for i in range(n):
        a = 2 * math.pi * i / n
        for r, z in prof:
            k = 1 + wob * noise.noise(Vector((math.cos(a) * 1.7 + c[0], math.sin(a) * 1.7 + c[1], z * 0.6)))
            v.append((c[0] + r * k * math.cos(a), c[1] + r * k * math.sin(a), c[2] + z))
    m = len(prof)
    for i in range(n):
        for j in range(m - 1):
            f.append((i * m + j, ((i + 1) % n) * m + j, ((i + 1) % n) * m + j + 1, i * m + j + 1))
    return obj("lathe", v, f, mat)


for k in range(9):   # mound houses round a plaza, open toward the dock (+X)
    a = 0.62 + (2 * math.pi - 1.24) * k / 8
    rr = 15.5 + 2.2 * (k % 2)
    c = (rr * math.cos(a), rr * math.sin(a) * 0.86, -0.4)
    h, w = random.uniform(3.6, 6.2), random.uniform(2.1, 2.9)
    lathe(c, [(w * 1.25, 0), (w * 1.12, 0.5), (w, h * 0.3), (w * 0.86, h * 0.55), (w * 0.58, h * 0.8), (w * 0.28, h * 0.95), (w * 0.16, h)], "ochre" if k % 3 == 0 else "hull", 72, 0.14)
    for j in range(4):
        z = 0.5 + h * 0.2 * j
        r_ = w * (1.12, 1.02, 0.88, 0.70)[j]
        pts = [(c[0] + r_ * 1.02 * math.cos(q * math.pi / 24), c[1] + r_ * 1.02 * math.sin(q * math.pi / 24), c[2] + z) for q in range(49)]
        _tube(pts, 0.06, "steel", 8)
        for q in range(0, 48, 2):
            bolt(pts[q], Vector((math.cos(q * math.pi / 24), math.sin(q * math.pi / 24), 0)), 0.05)
    d = Vector((-math.cos(a), -math.sin(a) * 0.86, 0)).normalized()
    s = Vector((-d.y, d.x, 0))
    p = Vector(c) + d * w * 1.02 + Vector((0, 0, 1.15))
    _ring(p, d, 0.82, 0.12, "brass", seg=48)
    bm_obj("dr", lambda b: bmesh.ops.create_cone(b, cap_ends=True, segments=40, radius1=0.78, radius2=0.78, depth=0.14), "teal", at(p - d * 0.03, d))
    _cyl(p - d * 0.02 + s * 0.4, p + d * 0.14 + s * 0.4, 0.06, "brass", seg=16)
    for q, (u, z) in enumerate(((1.35, 1.9), (-1.35, 1.8), (0.0, 2.7))):
        if z < h * 0.75:
            rw = w * (1 - 0.10 * z)
            e = (d * math.cos(u * 0.42) + s * math.sin(u * 0.42)).normalized()
            wp_ = Vector(c) + e * rw * 0.98 + Vector((0, 0, z))
            _ring(wp_, e, 0.28, 0.06, "brass", seg=32)
            bm_obj("wn", lambda b: bmesh.ops.create_cone(b, cap_ends=True, segments=28, radius1=0.26, radius2=0.26, depth=0.06), "warm", at(wp_, e))
    _tube([Vector(c) + Vector((0.1, 0, h - 0.2)), Vector(c) + Vector((0.25, 0.1, h + 0.9)), Vector(c) + Vector((0.75, 0.2, h + 1.5))], [0.22, 0.18, 0.22], "dark", 14)
    for j in range(5):
        q = Vector(c) + (d * 1.0 + s * random.uniform(-1.3, 1.3)).normalized() * (w * 1.35 + random.uniform(0, 0.8))
        if random.random() < 0.5:
            _cyl(q, q + Vector((0, 0, 0.8)), 0.32, random.choice(["red", "teal", "steel"]), seg=24, bevel=0.03)
        else:
            box(q + Vector((0, 0, 0.35)), (0.75, 0.6, 0.7), "wood", (0, 0, random.uniform(0, 3)), 0.03)
for k in range(7):   # rib arches over the dock lane, hung with lamps
    x = -9 + 3.6 * k
    pts = [Vector((x, math.cos(t) * 8.2, -0.4 + math.sin(t) * 8.6)) for t in [math.pi * i / 36 for i in range(37)]]
    _tube(pts, [0.42 - 0.20 * math.sin(math.pi * i / 36) for i in range(37)], "steel", 12)
    for i in range(2, 36, 2):
        bolt(pts[i] + Vector((0.41 - 0.20 * math.sin(math.pi * i / 36), 0, 0)), (1, 0, 0), 0.07)
    for t in (0.75, 1.57, 2.39):
        p = Vector((x, math.cos(t) * 8.0, -0.4 + math.sin(t) * 8.4))
        _cyl(p, p + Vector((0, 0, -1.2)), 0.02, "rubber", seg=8)
        _cyl(p + Vector((0, 0, -1.6)), p + Vector((0, 0, -1.2)), 0.16, "warm", seg=20)
        _cyl(p + Vector((0, 0, -1.2)), p + Vector((0, 0, -1.1)), 0.24, "dark", r2=0.10, seg=20)
for s in (1, -1):
    for i in range(5):
        _tube([Vector((-12 + 3 * j, s * (6.8 + 0.3 * i), 0.1 + 0.28 * i + 0.1 * math.sin(j + i))) for j in range(10)], 0.10 - 0.012 * i, random.choice(["brass", "steel", "red", "rubber"]), 10)
for i in range(26):
    box((-11.2 + 0.95 * i, 0, -0.42), (0.7, 11.5, 0.10), "wood", (0, 0, random.uniform(-0.02, 0.02)), 0.02)
# the receiving counter: a brass mouth that weighs what the workers bring
cc = Vector((-4.5, 6.0, -0.4))
box(cc + Vector((0, 0, 0.55)), (3.4, 1.2, 1.1), "hull", bevel=0.06)
box(cc + Vector((0, -0.1, 1.14)), (3.7, 1.5, 0.10), "wood", bevel=0.03)
box(cc + Vector((0, -0.34, 1.32)), (1.0, 0.72, 0.46), "hull", bevel=0.04)      # what the mouth stands on
box(cc + Vector((0, -0.18, 1.95)), (0.9, 0.5, 0.9), "dark", bevel=0.05)
_ring(cc + Vector((0, -0.62, 1.95)), (0, -1, 0), 0.62, 0.14, "brass", seg=56)
_ring(cc + Vector((0, -0.58, 1.95)), (0, -1, 0), 0.42, 0.07, "dark", seg=48)
bm_obj("mouth", lambda b: bmesh.ops.create_cone(b, cap_ends=True, segments=40, radius1=0.5, radius2=0.2, depth=0.9), "dark", at(cc + Vector((0, -0.1, 1.95)), (0, -1, 0)))
for k in range(10):
    a = k * math.pi / 5
    _tube([cc + Vector((0.60 * math.cos(a), -0.66, 1.95 + 0.60 * math.sin(a))), cc + Vector((0.48 * math.cos(a), -0.80, 1.95 + 0.48 * math.sin(a))), cc + Vector((0.30 * math.cos(a), -0.74, 1.95 + 0.30 * math.sin(a)))], [0.07, 0.05, 0.015], "claw", 10)
for s in (-1.4, 1.4):
    _cyl(cc + Vector((s, 0, 1.12)), cc + Vector((s, 0, 3.4)), 0.07, "steel", seg=14)
    _cyl(cc + Vector((s, 0, 3.0)), cc + Vector((s, 0, 3.4)), 0.15, "warm", seg=18)
box(cc + Vector((0, 0.1, 3.45)), (3.2, 0.12, 0.6), "ochre", bevel=0.03)
flush("warren")

# ---- salvage --------------------------------------------------------------------------------------------------------------------------------
DENSITY = 3.0
SM_ = dict(red=metal("s_red", (0.26, 0.05, 0.03), 0.45), teal=metal("s_teal", (0.08, 0.17, 0.16), 0.5), steel=metal("s_steel", (0.2, 0.19, 0.18), 0.45), ochre=metal("s_ochre", (0.36, 0.2, 0.06), 0.5), dark=metal("s_dark", (0.04, 0.04, 0.038), 0.4))
DENSITY = 1.0
M.update(SM_)
box((0, 0, 0.20), (0.50, 0.30, 0.36), "teal", bevel=0.03)   # a battery
for s in (-0.14, 0.14):
    _cyl((s, 0, 0.38), (s, 0, 0.45), 0.035, "brass" if False else "steel", seg=20)
for k in range(6):
    box((-0.2 + 0.08 * k, -0.155, 0.2), (0.03, 0.02, 0.30), "dark", bevel=0.006)
_tube([(-0.14, 0, 0.45), (-0.1, 0.05, 0.56), (0.1, 0.05, 0.56), (0.14, 0, 0.45)], 0.018, "rubber", 12)
flush("salv0")
_cyl((0, 0, 0), (0, 0, 0.75), 0.24, "red", seg=48, bevel=0.015)   # a canister
for z in (0.06, 0.38, 0.69):
    _ring((0, 0, z), (0, 0, 1), 0.245, 0.018, "steel", seg=56)
_cyl((0.1, 0, 0.75), (0.1, 0, 0.82), 0.04, "steel", seg=24)
_ring((-0.06, 0, 0.80), (0, 1, 0), 0.07, 0.014, "steel", seg=32)
flush("salv1")
box((0, 0, 0.17), (0.62, 0.26, 0.34), "ochre", bevel=0.025)   # a radio
_ring((-0.15, -0.135, 0.18), (0, -1, 0), 0.115, 0.014, "steel", seg=40)
for k in range(7):
    box((-0.15, -0.138, 0.10 + 0.027 * k), (0.2, 0.012, 0.010), "dark", bevel=0.002)
for k in range(3):
    _cyl((0.08 + 0.09 * k, -0.13, 0.11), (0.08 + 0.09 * k, -0.165, 0.11), 0.03, "steel", seg=24)
box((0.17, -0.133, 0.24), (0.24, 0.012, 0.08), "dark", bevel=0.004)
_cyl((0.27, 0.08, 0.34), (0.40, 0.10, 0.95), 0.008, "steel", seg=10)
flush("salv2")
_ring((0, 0, 0.10), (0, 0.15, 1), 0.28, 0.07, "steel", seg=56)   # a gear wheel
for k in range(16):
    a = k * math.pi / 8
    box((0.37 * math.cos(a), 0.37 * math.sin(a), 0.10 + 0.056 * math.sin(a) * -1), (0.09, 0.08, 0.12), "steel", (0, 0, a), 0.012)
for k in range(4):
    a = k * math.pi / 4
    _cyl((0.28 * math.cos(a), 0.28 * math.sin(a), 0.10), (-0.28 * math.cos(a), -0.28 * math.sin(a), 0.10), 0.03, "dark", seg=16)
_cyl((0, 0, 0.02), (0, 0, 0.2), 0.08, "dark", seg=32, bevel=0.01)
flush("salv3")

# ---- what a walking person bumps into: plain shapes over the real ones, never drawn ------------------------------------------
M.update(CM)


def solid(name, part, pieces):
    v, f = [], []
    for pv_, pf_ in pieces:
        n_ = len(v)
        v += pv_
        f += [tuple(n_ + k for k in q) for q in pf_]
        n_ = len(v)      # and the other side of it: a person can come at it from either
        v += pv_
        f += [tuple(n_ + k for k in reversed(q)) for q in pf_]
    obj(name, v, f, "rubber", smooth=False)
    flush(part)


def block(c, s_, yaw=0.0):
    c = Vector(c)
    v = [c + Vector((x * s_[0] / 2, y * s_[1] / 2, z * s_[2] / 2)) for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)]
    return v, [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]


P_ = []
v, f, N1, N2 = [], [], 28, 40          # the lining, as seen from inside
for i in range(N1 + 1):
    x = -5.95 + (4.25 + 5.95) * i / N1
    for k in range(N2):
        p = cs(max(x, X0), 2 * math.pi * k / N2, -0.075)
        v.append(Vector((x, p.y, max(p.z, CY - 1.04))))
for i in range(N1):
    for k in range(N2):
        f.append((i * N2 + k, i * N2 + (k + 1) % N2, (i + 1) * N2 + (k + 1) % N2, (i + 1) * N2 + k))
P_.append((v, f))
P_.append(block((-0.85, 0, CY - 1.04 - 0.10), (10.2, 2.2, 0.20)))                                         # floor, top at 1.41
P_.append(block((4.30, 0, CY), (0.1, 2.6, 2.6)))
for s in (1, -1):
    P_.append(block((-5.93, s * (HW + 0.62), 2.4), (0.10, 1.0, 2.4)))                                       # wall beside the hatch
    P_.append(block((EX - 0.45, s * 0.60, CY - 0.75), (0.62, 1.0, 0.66)))                                  # console
P_.append(block((-5.93, 0, HZ1 + 0.5), (0.10, 2.4, 0.8)))
P_.append(block((0.65, -1.20, CY + 0.22), (1.06, 0.30, 1.06)))
P_.append(block((-5.96, 0, HZ0 - 0.10), (0.14, 2 * HW + 0.3, 0.14)))                                             # sill, and the step down to the lower petal
w_ = HW + 0.10     # a slope, so that feet never catch on it however the ship lies
P_.append(([Vector((x_, y_, z_)) for y_ in (-w_, w_) for x_, z_ in ((-6.15, 1.03), (-5.92, 1.41), (-5.92, 0.95), (-6.15, 0.95))], [(0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (0, 3, 2, 1), (4, 5, 6, 7)]))
P_.append(block((EX - 1.72, 0, CY - 0.75), (0.62, 0.60, 0.60)))                                            # seat
P_.append(block((EX - 1.98, 0, CY - 0.30), (0.20, 0.56, 1.0)))
solid("cabincol", "colcabin", P_)
P_ = []
v, f, N1, N2 = [], [], 44, 40
for i in range(N1 + 1):
    x = 6.9 - 12.95 * i / N1
    v += [surf(x, 2 * math.pi * k / N2, 0.10) for k in range(N2)]
for i in range(N1):
    for k in range(N2):
        f.append((i * N2 + k, i * N2 + (k + 1) % N2, (i + 1) * N2 + (k + 1) % N2, (i + 1) * N2 + k))
f.append(tuple(reversed(range(N2))))
P_.append((v, f))
for s in (1, -1):
    c_, a_ = Vector((3.75, s * 1.62, 2.0)), Vector((0.30, s * 0.94, 0.02)).normalized()
    q_ = a_.orthogonal().normalized()
    t_ = a_.cross(q_)
    v = [c_ + a_ * h + (q_ * math.cos(k * math.pi / 12) + t_ * math.sin(k * math.pi / 12)) * 1.08 for h in (-0.2, 0.45) for k in range(24)]
    P_.append((v, [(k, (k + 1) % 24, 24 + (k + 1) % 24, 24 + k) for k in range(24)] + [tuple(range(24)), tuple(range(24, 48))]))
    p = top(-3.1, s * 0.55)
    P_.append(block(p + Vector((-0.15, s * 0.05, 0.5)), (0.40, 0.36, 1.1)))
solid("bodycol", "colbody", P_)

# ---- what goes into the sockets. Frame: on the socket's ring, z away from it, x along the ship -------------------------------
M.update(CM)


def plug():
    fcyl(UNIT, (0, 0, -0.042), (0, 0, 0.004), 0.086, "steel", seg=48, bevel=0.003)
    flange((0, 0, 0.009), (0, 0, 1), 0.02, 0.135, 0.022, 6, "steel", 0.009)
    for k in range(3):
        a = 2 * math.pi * k / 3 + 1.05
        G = Fr((0, 0, 0.02), (math.cos(a), math.sin(a), 0), (0, 0, 1))
        fbox(G, 0.06, 0.155, -0.020, 0.020, -0.008, 0.012, "brass", bevel=0.002)


def frame_(x, y, z0, z1, r=0.016):
    """Four posts and the rails between them, bolted at every corner."""
    for e1 in (-1, 1):
        for e2 in (-1, 1):
            cyl((e1 * x, e2 * y, z0), (e1 * x, e2 * y, z1), r, "steel")
        for z in (z0 + 0.03, z1 - 0.02):
            cyl((e1 * x, -y, z), (e1 * x, y, z), r * 0.8, "steel")
            cyl((-x, e1 * y, z), (x, e1 * y, z), r * 0.8, "steel")
            for e2 in (-1, 1):
                cyl((e1 * x, e2 * y, z - 0.022), (e1 * x, e2 * y, z + 0.022), r * 1.5, "dark", seg=6)


def base_(x, y):
    plug()
    box((0, 0, 0.052), (2 * x + 0.05, 2 * y + 0.05, 0.05), "dark", bevel=0.008)
    for e1 in (-1, 1):
        for e2 in (-1, 1):
            bolt((e1 * x, e2 * y, 0.080), (0, 0, 1), 0.012)


def done(name):
    PIVOT[name] = (0, 0, 0)
    flush(name)


# a rack
base_(0.34, 0.17)
frame_(0.34, 0.17, 0.07, 1.02)
for z in (0.36, 0.66, 0.96):
    box((0, 0, z), (0.70, 0.36, 0.022), "wood", bevel=0.004)
    cyl((-0.34, -0.17, z + 0.07), (0.34, -0.17, z + 0.07), 0.007, "brass")
done("mod_rack")
# mushrooms
base_(0.34, 0.17)
frame_(0.34, 0.17, 0.07, 0.98)
random.seed(31)
for z in (0.28, 0.62):
    box((0, 0, z), (0.66, 0.34, 0.11), "dark", bevel=0.012)
    box((0, 0, z + 0.055), (0.62, 0.30, 0.02), "leather", bevel=0.008)
    for k in range(26):
        q = Vector((random.uniform(-0.28, 0.28), random.uniform(-0.12, 0.12), z + 0.06))
        h = random.uniform(0.04, 0.11)
        cyl(q, q + Vector((0, 0, h)), 0.010, "bone", r2=0.007)
        ball(q + Vector((0, 0, h)), random.uniform(0.020, 0.036), "hull", (1, 1, 0.62), sub=2)
    cyl((-0.30, 0, z + 0.27), (0.30, 0, z + 0.27), 0.016, "cyan")
    for e in (-1, 1):
        cyl((e * 0.30, 0, z + 0.27), (e * 0.345, 0, z + 0.27), 0.024, "dark", seg=6)
done("mod_shroom")
# a water still: a tank in straps, a coil, a tap
base_(0.30, 0.17)
fcyl(UNIT, (0, 0, 0.08), (0, 0, 0.86), 0.185, "teal", seg=64, bevel=0.012)
ball((0, 0, 0.86), 0.18, "teal", (1, 1, 0.45))
for z in (0.22, 0.72):
    ring((0, 0, z), (0, 0, 1), 0.190, 0.012, "brass")
    for e in (-1, 1):
        box((e * 0.215, 0, z), (0.07, 0.05, 0.05), "dark", bevel=0.005)
        cyl((e * 0.25, 0, z - 0.05), (e * 0.25, 0, z + 0.05), 0.010, "brass", seg=6)
for e in (-1, 1):
    cyl((e * 0.25, 0, 0.07), (e * 0.25, 0, 0.80), 0.016, "steel")
flange((0, 0, 0.925), (0, 0, 1), 0.02, 0.075, 0.02, 8, "brass", 0.008)
tube(smooth([Vector((0, 0, 0.94)), Vector((0, 0, 1.04)), Vector((0.16, 0.05, 1.05)), Vector((0.27, 0.08, 0.9))] + [Vector((0.27 + 0.045 * math.cos(q), 0.08 + 0.045 * math.sin(q), 0.86 - 0.030 * q)) for q in range(0, 17)], 4), 0.010, "brass", 10)
cyl((0, -0.17, 0.20), (0, -0.25, 0.20), 0.016, "brass")
cyl((0, -0.24, 0.20), (0, -0.24, 0.155), 0.012, "brass")
cyl((0, -0.222, 0.20), (0, -0.222, 0.245), 0.008, "steel")
box((0, -0.222, 0.25), (0.07, 0.014, 0.012), "red", bevel=0.003)
done("mod_tank")
# a bench with a vice
base_(0.34, 0.17)
frame_(0.34, 0.17, 0.07, 0.80, 0.020)
box((0, 0, 0.825), (0.78, 0.42, 0.05), "wood", bevel=0.008)
box((0, 0.0, 0.30), (0.66, 0.34, 0.022), "wood", bevel=0.004)
box((-0.20, -0.06, 0.885), (0.16, 0.14, 0.07), "dark", bevel=0.01)
for e in (-0.06, 0.02):
    box((-0.20, -0.06 + e, 0.95), (0.15, 0.030, 0.09), "steel", bevel=0.006)
cyl((-0.20, -0.20, 0.935), (-0.20, 0.02, 0.935), 0.012, "chrome")
cyl((-0.25, -0.20, 0.935), (-0.15, -0.20, 0.935), 0.007, "steel")
for e in (-1, 1):
    bolt((-0.20 + e * 0.065, -0.115, 0.922), (0, 0, 1), 0.010)
for k in range(3):
    cyl((0.10 + 0.08 * k, 0.12, 0.85), (0.10 + 0.08 * k, 0.12, 0.95 + 0.02 * k), 0.014, ("red", "teal", "brass")[k])
done("mod_bench")
# for the wall: a lamp on an arm, a locker
plug()
cyl((0, 0, 0.03), (0, 0, 0.10), 0.030, "dark")
tube(smooth([Vector((0, 0, 0.09)), Vector((0, 0.03, 0.20)), Vector((0, 0.10, 0.28)), Vector((0, 0.16, 0.30))], 6), 0.014, "steel", 12)
cyl((0, 0.15, 0.30), (0, 0.19, 0.30), 0.024, "brass", seg=6)
cyl((0, 0.19, 0.30), (0, 0.02, 0.30), 0.05, "dark", r2=0.10, seg=40)
cyl((0, 0.03, 0.30), (0, 0.010, 0.30), 0.085, "warm", seg=40)
ring((0, 0.02, 0.30), (0, 1, 0), 0.10, 0.008, "brass")
done("mod_lamp")
plug()
box((0, 0, 0.17), (0.50, 0.42, 0.26), "teal", bevel=0.014)
box((0, 0, 0.306), (0.44, 0.36, 0.022), "hull", bevel=0.008)
cyl((0.17, 0, 0.315), (0.17, 0, 0.345), 0.014, "brass")
cyl((0.17, -0.045, 0.342), (0.17, 0.045, 0.342), 0.009, "brass")
for e in (-0.12, 0.12):
    cyl((-0.228, e - 0.03, 0.316), (-0.228, e + 0.03, 0.316), 0.012, "steel")
    box((-0.205, e, 0.320), (0.05, 0.05, 0.008), "dark", bevel=0.002)
    bolt((-0.20, e, 0.326), (0, 0, 1), 0.007)
done("mod_locker")
# ---- what a worker carries: the digger (x ahead, origin in the grip) and its turning head; the prop
M.update(SHIP_M)
cyl((-0.10, 0, 0.02), (0.16, 0, 0.02), 0.055, "ochre", seg=40, bevel=0.006)
flange((0.15, 0, 0.02), (1, 0, 0), 0.03, 0.078, 0.02, 8, "dark", 0.008)
cyl((0.16, 0, 0.02), (0.24, 0, 0.02), 0.066, "dark", r2=0.050, seg=40)
flange((0.232, 0, 0.02), (1, 0, 0), 0.022, 0.060, 0.016, 6, "steel", 0.006)
flange((-0.112, 0, 0.02), (1, 0, 0), 0.02, 0.066, 0.016, 8, "dark", 0.007)
link(UNIT, (-0.02, -0.02), 0.024, (-0.06, -0.15), 0.021, -0.017, 0.017, "leather")
link(UNIT, (-0.02, -0.02), 0.026, (0.02, -0.04), 0.016, -0.020, 0.020, "dark")
fbox(UNIT, 0.00, 0.014, -0.006, 0.006, -0.085, -0.045, "steel")
cyl((0.10, 0.05, 0.02), (0.10, 0.15, 0.02), 0.013, "steel")
cyl((0.10, 0.065, 0.02), (0.10, 0.155, 0.02), 0.020, "leather")
cyl((0.10, 0.045, 0.02), (0.10, 0.066, 0.02), 0.026, "brass", seg=6)
tube(smooth([Vector((-0.06, 0.02, 0.07)), Vector((-0.02, 0.03, 0.105)), Vector((0.08, 0.02, 0.10)), Vector((0.13, 0.0, 0.075))], 6), 0.010, "rubber", 10)
for q_ in ((-0.06, 0.02, 0.066), (0.13, 0.0, 0.072)):
    cyl(Vector(q_) - Vector((0, 0, 0.02)), Vector(q_) + Vector((0, 0, 0.014)), 0.016, "brass", seg=6)
CUT["dig_body"] = [(Vector((0.17, 0, 0.02)), Vector((0.4, 0, 0.02)), 0.0215, 0.0215)]
done("dig_body")
# the head turns on x; origin on its bearing (0.25, 0, 0.02 of the body)
cyl((-0.06, 0, 0), (0.03, 0, 0), 0.0185, "chrome")
cyl((0.008, 0, 0), (0.055, 0, 0), 0.052, "dark", seg=40, bevel=0.004)
for k in range(3):
    a = 2 * math.pi * k / 3
    e = Vector((0, math.cos(a), math.sin(a)))
    G = Fr(Vector((0.045, 0, 0)) + e * 0.040, (1, 0, 0), e)
    for q in (-1, 1):
        link(G, (0, 0.01), 0.018, (-0.015, -0.01), 0.018, *sorted((q * 0.012, q * 0.020)), "steel", bevel=0.001)
    cyl(G(0, -0.024, 0.01), G(0, 0.024, 0.01), 0.008, "brass", seg=6)
    pts = [G(0.16 * t, 0.012 * math.sin(t * 3), 0.012 + 0.075 * math.sin(t * 2.6) - 0.055 * t * t) for t in [q / 9 for q in range(10)]]
    tube(pts, [0.0115 * (1 - q / 9) ** 0.6 + 0.0015 for q in range(10)], "claw", 12)
cyl((0.05, 0, 0), (0.15, 0, 0), 0.022, "steel", r2=0.002)
done("dig_head")
# the prop: a screwed post between two plates, 2.1 m
cyl((0, 0, 0.0), (0, 0, 0.03), 0.17, "dark", seg=8)
cyl((0, 0, 0.03), (0, 0, 1.15), 0.048, "ochre", seg=32)
cyl((0, 0, 1.05), (0, 0, 1.17), 0.064, "dark", seg=6)
cyl((0, 0, 1.15), (0, 0, 2.05), 0.034, "steel", seg=32)
cyl((0, 0, 2.05), (0, 0, 2.08), 0.17, "dark", seg=8)
for k in range(4):
    a = math.pi * k / 2
    for z, d in ((0.03, 1), (2.05, -1)):
        G = Fr((0, 0, z), (math.cos(a), math.sin(a), 0), (0, 0, d))
        v = [G(0.02, -0.008, 0), G(0.15, -0.008, 0), G(0.02, -0.008, 0.16), G(0.02, 0.008, 0), G(0.15, 0.008, 0), G(0.02, 0.008, 0.16)]
        obj("rib", v, [(0, 1, 2), (5, 4, 3), (0, 3, 4, 1), (1, 4, 5, 2), (2, 5, 3, 0)], "dark", smooth=False)
cyl((-0.14, 0, 1.11), (0.14, 0, 1.11), 0.012, "brass")
done("prop")
