# Run by earthship_export.py right after the hull: the parts real machines are put together with, and the fore-limbs built
# from them. Nothing is stuck on: what turns has a pin in a fork, what slides has a gland, what stands has a bolted foot.
# JOINTS collects every pivot for the game (written to Source/UE5Game/OWEarthshipJoints.inl).
JOINTS = []


class Fr:
    """A local frame: x forward, y along the pin, z up; s scales it."""

    def __init__(self, p, x, z, s=1.0):
        self.p, self.x, self.s = Vector(p), Vector(x).normalized(), s
        self.y = Vector(z).cross(self.x).normalized()
        self.z = self.x.cross(self.y).normalized()

    def __call__(self, x=0, y=0, z=0):
        return self.p + (self.x * x + self.y * y + self.z * z) * self.s


UNIT = Fr((0, 0, 0), (1, 0, 0), (0, 0, 1))


def link(F, a, ra, b, rb, y0, y1, mat, bevel=0.006):
    """A plate round two centres (x, z), between y0 and y1: the cheek of a fork, a lever, a lug."""
    a, b = Vector((a[0], a[1])), Vector((b[0], b[1]))
    pts = [a + Vector((math.cos(q * math.pi / 16), math.sin(q * math.pi / 16))) * ra for q in range(32)] + [b + Vector((math.cos(q * math.pi / 16), math.sin(q * math.pi / 16))) * rb for q in range(32)]
    pts = sorted(set((round(p.x, 6), round(p.y, 6)) for p in pts))

    def half(ps):
        h = []
        for p in ps:
            while len(h) > 1 and (h[-1][0] - h[-2][0]) * (p[1] - h[-2][1]) - (h[-1][1] - h[-2][1]) * (p[0] - h[-2][0]) <= 1e-9:
                h.pop()
            h.append(p)
        return h[:-1]
    out = half(pts) + half(pts[::-1])
    n = len(out)
    v = [F(x, y, z) for y in (y0, y1) for x, z in out]
    return obj("link", v, [tuple(range(n)), tuple(range(2 * n - 1, n - 1, -1))] + [(k, k + n, (k + 1) % n + n, (k + 1) % n) for k in range(n)], mat, bevel=bevel * F.s)


def fbox(F, x0, x1, y0, y1, z0, z1, mat, taper=(1, 1), bevel=0.008):
    """A block in a frame; taper narrows its far (x1) end in y and z."""
    ym, zm = (y0 + y1) / 2, (z0 + z1) / 2
    v = []
    for x, ky, kz in ((x0, 1, 1), (x1, taper[0], taper[1])):
        for y, z in ((y0, z0), (y1, z0), (y1, z1), (y0, z1)):
            v.append(F(x, ym + (y - ym) * ky, zm + (z - zm) * kz))
    return obj("fbox", v, [(0, 1, 2, 3), (7, 6, 5, 4), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)], mat, bevel=bevel * F.s, smooth=False)


def fcyl(F, a, b, r, mat, seg=32, r2=None, bevel=0.0):
    return cyl(F(*a), F(*b), r * F.s, mat, seg=seg, r2=None if r2 is None else r2 * F.s, bevel=bevel * F.s)


def pin(F, x, z, r, w, mat="steel"):
    """A pin right through, its two heads, a keeper plate with two bolts, a grease nipple."""
    fcyl(F, (x, -w - 0.012, z), (x, w + 0.012, z), r, mat)
    for e in (-1, 1):
        fcyl(F, (x, e * w, z), (x, e * (w + 0.016), z), r * 1.45, "dark", bevel=0.003)
        fcyl(F, (x, e * (w + 0.010), z), (x, e * (w + 0.030), z), r * 0.75, "brass", seg=6)


def fork(F, x, z, r, rp, gap, t, foot, mat="dark", rf=None):
    """Two cheeks with a pin between them, on a foot at (x, z) in the same frame."""
    for e in (-1, 1):
        a, b = sorted((e * gap, e * (gap + t)))
        link(F, (x, z), r, foot, rf or r * 1.2, a, b, mat)
    pin(F, x, z, rp, gap + t)


def foot(p, d, r, h, n=8, mat="dark", rb=None, ribs=0, top=None):
    """A round flange on a surface, with its bolts (and ribs up to a column of radius top)."""
    p, d = Vector(p), Vector(d).normalized()
    cyl(p - d * 0.06, p + d * h, r, mat, seg=48, bevel=0.006)
    q = d.orthogonal().normalized()
    t = d.cross(q)
    for k in range(n):
        a = 2 * math.pi * (k + 0.5) / n
        bolt(p + (q * math.cos(a) + t * math.sin(a)) * r * 0.82 + d * (h + 0.004), d, rb or r * 0.085)
    for k in range(ribs):
        a = 2 * math.pi * k / ribs
        e = q * math.cos(a) + t * math.sin(a)
        F = Fr(p + d * h, e, d)
        v = [F(top * 0.7, -0.012, -0.01), F(r * 0.72, -0.012, -0.01), F(top * 0.7, -0.012, r * 0.75), F(top * 0.7, 0.012, -0.01), F(r * 0.72, 0.012, -0.01), F(top * 0.7, 0.012, r * 0.75)]
        obj("rib", v, [(0, 1, 2), (5, 4, 3), (0, 3, 4, 1), (1, 4, 5, 2), (2, 5, 3, 0)], mat, smooth=False)


def flange(p, d, r0, r1, t, n, mat="steel", rb=0.02):
    """A bolted ring round a round thing."""
    p, d = Vector(p), Vector(d).normalized()
    q = d.orthogonal().normalized()
    e = d.cross(q)
    v, seg = [], 72
    for r, h in ((r0, 0), (r1, 0), (r1, t), (r0, t)):
        v += [p + (q * math.cos(2 * math.pi * k / seg) + e * math.sin(2 * math.pi * k / seg)) * r + d * h for k in range(seg)]
    obj("flange", v, [(i * seg + k, ((i + 1) % 4) * seg + k, ((i + 1) % 4) * seg + (k + 1) % seg, i * seg + (k + 1) % seg) for i in range(4) for k in range(seg)], mat)
    for k in range(n):
        a = 2 * math.pi * k / n
        bolt(p + (q * math.cos(a) + e * math.sin(a)) * (r0 + r1) / 2 + d * (t + 0.003), d, rb)


def ram(name, lo, hi, r, rp, w, gap_eye=None):
    """A hydraulic ram as two parts in their own frames. Barrel: eye at 0, body along +x. Rod: eye at 0, shaft along +x.
    lo..hi: shortest and longest distance between the eyes. w: half width of an eye. rp: radius of the pins."""
    er = rp * 1.9
    BL = lo - er * 1.35                     # gland ends just short of the rod's eye when closed
    RL = lo - er * 1.6 - 0.02               # shaft ends just short of the barrel's floor when closed
    keep = BL + RL - hi
    print("RAM", name, "eyes", round(lo, 3), "to", round(hi, 3), "barrel", round(BL, 3), "shaft", round(RL, 3), "left in the bore", round(keep, 3))
    assert keep > 0.02, name
    F = UNIT
    fcyl(F, (0, -w, 0), (0, w, 0), er, "steel", bevel=0.002)
    link(F, (0, 0), er * 0.8, (er * 1.5, 0), r * 0.75, -w * 0.8, w * 0.8, "steel", bevel=0.002)
    fcyl(F, (er * 1.35, 0, 0), (BL, 0, 0), r, "ochre", bevel=0.004)
    fcyl(F, (er * 1.35, 0, 0), (er * 1.35 + 0.018, 0, 0), r * 1.13, "dark")
    fcyl(F, (BL - 0.04, 0, 0), (BL, 0, 0), r * 1.16, "dark", seg=32, bevel=0.003)      # gland nut
    fcyl(F, (BL - 0.065, 0, 0), (BL - 0.04, 0, 0), r * 1.07, "brass")
    for x in (er * 1.35 + 0.05, BL - 0.095):                                             # ports and the line between them
        fcyl(F, (x, 0, r * 0.7), (x, 0, r * 1.55), r * 0.20, "brass", seg=12)
    _t = tube([Vector((er * 1.35 + 0.05, 0, r * 1.45)), Vector((BL - 0.095, 0, r * 1.45))], r * 0.13, "steel", 10)
    CUT[name + "a"] = [(Vector((0, -w * 2, 0)), Vector((0, w * 2, 0)), rp * 1.12, rp * 1.12), (Vector((er * 1.6, 0, 0)), Vector((BL + 0.1, 0, 0)), r * 0.56 + 0.004, r * 0.56 + 0.004)]
    PIVOT[name + "a"] = (0, 0, 0)
    flush(name + "a")
    fcyl(F, (0, -w, 0), (0, w, 0), er, "steel", bevel=0.002)
    fcyl(F, (er * 0.5, 0, 0), (RL, 0, 0), r * 0.56, "chrome")
    fcyl(F, (er * 0.6, 0, 0), (er * 1.25, 0, 0), r * 0.60, "dark", seg=6)                # lock nut
    CUT[name + "b"] = [(Vector((0, -w * 2, 0)), Vector((0, w * 2, 0)), rp * 1.12, rp * 1.12)]
    PIVOT[name + "b"] = (0, 0, 0)
    flush(name + "b")
