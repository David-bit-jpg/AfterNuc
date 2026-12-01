# Run by earthship_export.py: the fore-limbs, built from earthship_kit.py.
# ---- the hand ----------------------------------------------------------------------------------------------------------------
# Angles the fingers, the thumb and the wrist go through, degrees; the game uses the same numbers (JOINTS).
FING, WRIST = (-12.0, 16.0), (-9.0, 11.0)
TIP, ANC = (-0.06, 0.36), (-0.80, 0.36)      # in a finger's own frame: the end of its lever, the foot of its ram (x, z)


def rotxz(p, deg):
    """A point (x, z) of the finger when it has curled by deg: +x goes toward -z."""
    a = math.radians(deg)
    return (p[0] * math.cos(a) + p[1] * math.sin(a), -p[0] * math.sin(a) + p[1] * math.cos(a))


def finger():
    F = UNIT
    fcyl(F, (0, -0.055, 0), (0, 0.055, 0), 0.115, "steel", bevel=0.004)
    for e in (-1, 1):      # bushes
        fcyl(F, (0, e * 0.050, 0), (0, e * 0.060, 0), 0.082, "brass")
    link(F, (0, 0), 0.085, TIP, 0.060, -0.030, 0.030, "dark")
    link(F, (0.10, 0.0), 0.070, (-0.03, 0.22), 0.045, -0.018, 0.018, "dark")          # web behind the lever
    fbox(F, 0.02, 0.20, -0.048, 0.048, -0.095, 0.095, "dark")
    fbox(F, 0.17, 0.30, -0.085, 0.085, -0.105, 0.105, "dark", (1.45, 1.2))
    fbox(F, 0.29, 0.46, -0.125, 0.125, -0.125, 0.125, "dark", (0.92, 0.92))            # shank the blade is shod on
    pts, rr = [], []
    for i in range(16):
        t = i / 15
        pts.append(Vector((0.40 + 0.98 * t, 0, -0.40 * t ** 2.1)))
        rr.append(0.150 * (1 - t) ** 0.70 + 0.010)
    tube(pts, rr, "claw", 18, flat=0.72)
    for x in (0.345, 0.425):     # two straps round shank and blade, drawn up with through bolts
        fbox(F, x - 0.022, x + 0.022, -0.142, 0.142, -0.140, 0.140, "steel")
        for e in (-1, 1):
            for z in (-0.06, 0.06):
                fcyl(F, (x, e * 0.140, z), (x, e * 0.160, z), 0.022, "brass", seg=6)
    for e in (-1, 1):
        fbox(F, 0.44, 0.62, e * 0.088 - 0.014, e * 0.088 + 0.014, -0.060, 0.030, "steel", (1, 0.45))   # cheeks that grip the blade
        fcyl(F, (0.53, e * 0.095, -0.015), (0.53, e * 0.118, -0.015), 0.020, "brass", seg=6)
    CUT["finger"] = [(Vector((0, -0.2, 0)), Vector((0, 0.2, 0)), 0.0585, 0.0585), (Vector((TIP[0], -0.2, TIP[1])), Vector((TIP[0], 0.2, TIP[1])), 0.0265, 0.0265)]
    # the ram's rod is forked over the lever: here the lever carries the pin, the rod's eye is split (see fram)
    PIVOT["finger"] = (0, 0, 0)
    flush("finger")


def fram():
    """The finger's ram: its rod ends in a fork over the lever, with the pin in it."""
    L = [(Vector(rotxz(TIP, a)) - Vector(ANC)).length for a in [FING[0] + (FING[1] - FING[0]) * k / 20 for k in range(21)]]
    lo, hi = min(L), max(L)
    r, er = 0.050, 0.050
    BL, RL = lo - 0.145, lo - 0.115
    print("RAM fram eyes", round(lo, 3), "to", round(hi, 3), "left in the bore", round(BL + RL - hi, 3))
    assert BL + RL - hi > 0.02
    F = UNIT
    fcyl(F, (0, -0.030, 0), (0, 0.030, 0), er, "steel", bevel=0.002)
    link(F, (0, 0), 0.038, (0.07, 0), 0.034, -0.024, 0.024, "steel", bevel=0.002)
    fcyl(F, (0.062, 0, 0), (BL, 0, 0), r, "ochre", bevel=0.003)
    fcyl(F, (0.062, 0, 0), (0.080, 0, 0), r * 1.12, "dark")
    fcyl(F, (BL - 0.035, 0, 0), (BL, 0, 0), r * 1.15, "dark", bevel=0.003)
    fcyl(F, (BL - 0.055, 0, 0), (BL - 0.035, 0, 0), r * 1.06, "brass")
    for x in (0.11, BL - 0.085):
        fcyl(F, (x, 0, r * 0.7), (x, 0, r * 1.5), 0.011, "brass", seg=12)
    tube([Vector((0.11, 0, r * 1.4)), Vector((BL - 0.085, 0, r * 1.4))], 0.007, "steel", 10)
    CUT["frama"] = [(Vector((0, -0.1, 0)), Vector((0, 0.1, 0)), 0.0285, 0.0285), (Vector((0.085, 0, 0)), Vector((BL + 0.1, 0, 0)), 0.0315, 0.0315)]
    PIVOT["frama"] = (0, 0, 0)
    flush("frama")
    for e in (-1, 1):
        a, b = sorted((e * 0.036, e * 0.056))
        link(F, (0, 0), 0.048, (0.095, 0), 0.036, a, b, "steel", bevel=0.002)
    fbox(F, 0.080, 0.118, -0.056, 0.056, -0.036, 0.036, "steel")
    fcyl(F, (0, -0.064, 0), (0, 0.064, 0), 0.0235, "brass")
    for e in (-1, 1):
        fcyl(F, (0, e * 0.055, 0), (0, e * 0.070, 0), 0.032, "dark", seg=6)
    fcyl(F, (0.110, 0, 0), (RL, 0, 0), 0.0275, "chrome")
    PIVOT["framb"] = (0, 0, 0)
    flush("framb")


def hand(sh):
    """The left fore-limb. Everything is placed in ship coordinates; the game moves it about the pins recorded in JOINTS."""
    sh = Vector(sh)
    Z_ = 1.12
    ax = Vector((0.30, 0.94, 0.02)).normalized()
    c0, c1, RD = -0.12, 0.54, 0.90
    S1 = sh + ax * 0.42
    q = ax.orthogonal().normalized()
    t = ax.cross(q)
    ringpt = lambda a, r, c: sh + ax * c + (q * math.cos(a) + t * math.sin(a)) * r
    cyl(sh + ax * c0, sh + ax * c1, RD, "dark", seg=72, bevel=0.02)
    flange(sh + ax * (c1 - 0.02), ax, RD - 0.16, RD - 0.02, 0.05, 24, "steel", 0.032)
    flange(sh + ax * (c1 - 0.02), ax, 0.50, 0.63, 0.045, 18, "brass", 0.024)             # keeps the ball in
    for k in range(6):      # ribs of the casting between the two rings
        a = math.pi * k / 3
        F = Fr(sh + ax * (c1 - 0.01), q * math.cos(a) + t * math.sin(a), ax)
        fbox(F, 0.60, 0.76, -0.03, 0.03, -0.03, 0.035, "dark")
    for k in range(44):
        a = k * math.pi / 22
        d = q * math.cos(a) + t * math.sin(a)
        bm_obj("tooth", lambda b: bmesh.ops.create_cube(b, size=1), "steel", at(sh + ax * 0.30 + d * (RD + 0.02), d, (0.07, 0.07, 0.12)))
    PIVOT["shoulderL"] = tuple(S1)
    flush("shoulderL")
    # ---- forearm
    el = sh + (ax * 1.05 + Vector((0.25, 0, -0.1))) * Z_
    sw = 0.30
    fw = Vector((math.cos(sw), 0, math.sin(sw)))
    up = fw.cross(ax).normalized()
    up = up if up.z > 0 else -up
    rot = Matrix.Rotation(sw, 3, ax)
    pf = rot @ Vector((0.88, 0.40, -0.10)).normalized()
    pn = rot @ (lambda n, f: (n - f * n.dot(f)).normalized())(Vector((-0.36, 0.90, -0.12)).normalized(), Vector((0.88, 0.40, -0.10)).normalized())
    pw = pf.cross(pn).normalized()
    ball(S1, 0.46, "steel", sub=4)
    ad = (el - S1).normalized()
    A = Fr(S1, ad, pw)                       # x along the arm, z near the wrist pin's direction
    Lg = (el - S1).length
    fcyl(A, (0.30, 0, 0), (0.50, 0, 0), 0.20, "steel", seg=48)
    flange(A(0.475, 0, 0), ad, 0.12, 0.275, 0.035, 12, "dark", 0.020)
    flange(A(0.515, 0, 0), ad, 0.10, 0.265, 0.03, 0, "steel")
    fbox(A, 0.53, Lg - 0.24, -0.15, 0.15, -0.17, 0.17, "ochre", (1.0, 1.9))              # the beam
    for e in (-1, 1):                         # flanges of the beam, ribs, and the holes that lighten it
        fbox(A, 0.55, Lg - 0.22, -0.19, 0.19, e * 0.165 - 0.02, e * 0.165 + 0.02, "ochre", (1.0, 1.0)) if False else None
        for x in (0.565, 0.645):
            fbox(A, x - 0.014, x + 0.014, e * 0.165 - 0.025, e * 0.165 + 0.025, -0.17 - 0.95 * (x - 0.53), 0.17 + 0.95 * (x - 0.53), "ochre", bevel=0.004)
        for x in (0.605,):
            ring(A(x, e * 0.150, 0), A.y, 0.045, 0.014, "steel", seg=32)
        hose_ = [A(0.545, e * 0.185, 0.09), A(0.60, e * 0.195, 0.11), A(0.66, e * 0.195, 0.16)]
        tube(hose_, 0.016, "steel", 10)
        for p_ in hose_:
            cyl(p_ - A.y * e * 0.05, p_ + A.y * e * 0.014, 0.026, "brass", seg=6)
    W = Fr(el, pf, pn)                        # wrist: x along the palm, y = along the pin, z out of the palm
    W_y = W.y
    inb = W.p - ad * 0.30
    to = lambda p: ((p - W.p).dot(W.x), (p - W.p).dot(W.z))
    for e in (-1, 1):
        a, b = sorted((e * 0.245, e * 0.345))
        link(W, (0, 0), 0.195, to(inb), 0.17, a, b, "ochre", bevel=0.012)
        fcyl(W, (0, e * 0.335, 0), (0, e * 0.375, 0), 0.150, "steel", bevel=0.006)
        for k in range(6):
            bolt(W(0.128 * math.cos(k * math.pi / 3), e * 0.376, 0.128 * math.sin(k * math.pi / 3)), W.y * e, 0.016)
    fbox(Fr(inb, W.y, ad), -0.345, 0.345, -0.13, 0.13, -0.10, 0.03, "ochre", bevel=0.015)
    HCUT = [(W(0, e * 0.389, 0), W(0, e * 0.6, 0), 0.114, 0.114) for e in (-1, 1)] + [(W(0, -0.6, 0), W(0, 0.6, 0), 0.088, 0.088), (W(0, -0.243, 0), W(0, 0.243, 0), 0.182, 0.182)]
    # feet of the wrist rams on the arm, and the cups of the two big rams
    WA_ = inb + pf * 0.17
    HF = Fr(W.p, pf, pn)
    wa = (-0.06, -0.37)
    for e in (-1, 1):
        G = Fr(W(0, e * 0.148, 0), pf, pn)
        for g in (-1, 1):
            a, b = sorted((g * 0.036, g * 0.060))
            link(G, wa, 0.055, (to(inb)[0] - 0.05, to(inb)[1] - 0.05), 0.07, a, b, "dark")
        pin(G, wa[0], wa[1], 0.026, 0.060)
    root = sh + Vector((-1.5, 0, 0)) * Z_
    BALLS = []
    for k, (dx, an, u_) in enumerate(((0.0, 0.45, 0.66), (0.2, -0.60, -0.60))):
        e_ = el + up * u_ * Z_ + ax * (-0.07 if k == 0 else -0.10)
        d_ = up * math.copysign(1, u_)
        base = inb + d_ * 0.37
        dd = (e_ - base).normalized()
        cyl(base - dd * 0.02, e_ - dd * 0.02, 0.115, "dark", r2=0.135, seg=32)
        flange(base + dd * 0.0, dd, 0.08, 0.185, 0.03, 8, "dark", 0.016)
        cyl(e_ - dd * 0.17, e_ + dd * 0.005, 0.190, "dark", seg=40, bevel=0.006)
        flange(e_ - dd * 0.02, dd, 0.155, 0.212, 0.03, 8, "steel", 0.013)
        BALLS.append((surf(root.x + dx, an, 0.68 if k == 0 else 0.72), e_))
    PIVOT["handL"] = tuple(S1)
    flush("handL")
    # ---- palm: a dished casting on the wrist pin
    pc = el + pf * 1.10 + ax * 0.134
    NU, NV = 16, 20
    cup = lambda u, w: 0.20 * (w * w + 0.5 * u * u) * Z_
    v, f = [], []
    for side in (1, -1):
        for iu in range(NU + 1):
            for iv in range(NV + 1):
                u, w = iu / NU * 2 - 1, iv / NV * 2 - 1
                k = 1 - 0.18 * abs(u) ** 3
                v.append(pc + (pf * u * 0.80 * k + pw * (0.98 - 0.14 * u * u) * w) * Z_ + pn * (cup(u, w) - (0.18 * math.sqrt(max(0.02, 1 - 0.92 * max(abs(u), abs(w)) ** 4)) if side < 0 else 0.0)))
    n1 = (NU + 1) * (NV + 1)
    for sd in (0, 1):
        for iu in range(NU):
            for iv in range(NV):
                p = sd * n1 + iu * (NV + 1) + iv
                q4 = (p, p + 1, p + NV + 2, p + NV + 1)
                f.append(q4 if sd else tuple(reversed(q4)))
    rim = [iv for iv in range(NV + 1)] + [(iu + 1) * (NV + 1) - 1 for iu in range(1, NU + 1)] + [NU * (NV + 1) + iv for iv in range(NV - 1, -1, -1)] + [iu * (NV + 1) for iu in range(NU - 1, 0, -1)]
    for a, b in zip(rim, rim[1:] + rim[:1]):
        f.append((a, b, b + n1, a + n1))
    obj("palm", v, f, "ochre", bevel=0.0)
    back = lambda u, w, h=0.0: pc + (pf * u * 0.80 * (1 - 0.18 * abs(u) ** 3) + pw * (0.98 - 0.14 * u * u) * w) * Z_ + pn * (cup(u, w) - 0.18 * math.sqrt(max(0.02, 1 - 0.92 * max(abs(u), abs(w)) ** 4)) - h)
    for w in (-0.28, 0.28):       # ribs of the casting
        tube([back(u, w, 0.0) for u in (-0.85, -0.5, -0.1, 0.3, 0.7, 0.88)], 0.045, "ochre", 12)
    for u in (-0.62,):
        tube([back(u, w, 0.0) for w in (-0.85, -0.6, -0.3, 0, 0.3, 0.6, 0.85)], 0.05, "ochre", 12)
    # the knuckle of the wrist: a boss between the arm's cheeks, webs to the palm
    fcyl(W, (0, -0.232, 0), (0, 0.232, 0), 0.168, "dark", seg=48, bevel=0.006)
    for y in (-0.19, 0.0, 0.19):
        tp = to(back(-0.62, y / 1.1))
        link(W, (0, 0), 0.12, (tp[0], tp[1] + 0.02), 0.07, y - 0.04, y + 0.04, "dark", bevel=0.008)
    for e in (-1, 1):
        fcyl(W, (0, e * 0.215, 0), (0, e * 0.238, 0), 0.115, "brass")
    fcyl(W, (0, -0.41, 0), (0, 0.41, 0), 0.082, "steel", seg=48)       # the wrist's pin, fast in the palm, turning in the arm's cheeks
    for e in (-1, 1):
        fcyl(W, (0, e * 0.393, 0), (0, e * 0.432, 0), 0.105, "brass", seg=6)
    # the wrist rams' forks on the back of the palm
    wb = (to(back(-0.08, 0))[0], to(back(-0.08, 0))[1] - 0.12)
    for e in (-1, 1):
        G = Fr(W(0, e * 0.148, 0), pf, pn)
        for g in (-1, 1):
            a, b = sorted((g * 0.036, g * 0.060))
            link(G, wb, 0.055, (wb[0] + 0.0, wb[1] + 0.10), 0.07, a, b, "dark")
        pin(G, wb[0], wb[1], 0.026, 0.060)
        fbox(G, wb[0] - 0.09, wb[0] + 0.13, -0.075, 0.075, wb[1] + 0.075, wb[1] + 0.155, "dark")
        a_, b_ = G(wa[0], 0, wa[1]), G(wb[0], 0, wb[1])
        HCUT += [(a_ + (b_ - a_).normalized() * 0.048, b_, 0.084, 0.10)]
        JOINTS.append(("wristram", G(wa[0], 0, wa[1]), G(wb[0], 0, wb[1]), pn))
    # five fingers and the thumb: forks at the edge, pins, feet for their rams
    def seat(F, thumb=False):
        for e in (-1, 1):
            a, b = sorted((e * 0.067, e * 0.122))
            link(F, (0, 0), 0.135, (-0.36, 0.05), 0.055, a, b, "dark", bevel=0.008)
            fcyl(F, (0, e * 0.115, 0), (0, e * 0.140, 0), 0.100, "steel", bevel=0.004)
        pin(F, 0, 0, 0.054, 0.140)
        fbox(F, -0.36, -0.21, -0.122, 0.122, -0.02, 0.10, "dark")
        zb = max(((back(u_, 0.9 * (F.p - pc).dot(pw) / 1.0976) - F.p).dot(F.z) / F.s for u_ in (-0.05, 0.1, 0.25)))
        for e in (-1, 1):
            a, b = sorted((e * 0.036, e * 0.060))
            link(F, ANC, 0.050, (ANC[0] - 0.07, max(zb, ANC[1] - 0.26)), 0.060, a, b, "dark")
        pin(F, ANC[0], ANC[1], 0.0255, 0.060)
        fbox(F, ANC[0] - 0.18, ANC[0] + 0.09, -0.070, 0.070, zb - 0.02, zb + 0.07, "dark")
        for x in (-0.15, 0.06):
            for y in (-0.048, 0.048):
                bolt(F(ANC[0] + x, y, zb + 0.074), F.z, 0.014)
    for k, w in enumerate((-0.80, -0.40, 0.0, 0.40, 0.80)):
        sc = (0.88, 1.02, 1.08, 1.02, 0.88)[k]
        F = Fr(pc + pf * (0.735 + 0.17) + pw * w * 0.96 * Z_ + pn * (cup(1, w) - 0.07 - (0.08 if abs(w) > 0.7 else 0)), pf + pw * w * 0.16, -pn, sc)
        seat(F)
        JOINTS.append(("finger", F.p, F.x, F.z, sc))
    F = Fr(back(-0.30, -0.98, 0.27) - pw * 0.18, pf * 0.80 - pw * 0.60, pf * 0.60 + pw * 0.80, 0.74)
    def down(p, sink=0.05):
        """The spot on the back of the palm under a point."""
        u = max(-0.85, min(0.85, (p - pc).dot(pf) / 0.8 / Z_))
        return back(u, max(-0.88, min(0.88, (p - pc).dot(pw) / 0.95 / Z_)), -sink)
    for e in (-1, 1):
        a, b = sorted((e * 0.067, e * 0.122))
        link(F, (0, 0), 0.135, (-0.34, 0.02), 0.11, a, b, "dark", bevel=0.008)
        fcyl(F, (0, e * 0.115, 0), (0, e * 0.140, 0), 0.100, "steel", bevel=0.004)
    pin(F, 0, 0, 0.054, 0.140)
    fbox(F, -0.45, -0.24, -0.122, 0.122, -0.09, 0.12, "dark")
    for x_, z_, r_ in ((-0.36, 0.03, 0.085), (ANC[0] - 0.16, ANC[1], 0.060)):
        p_ = F(x_, 0, z_)
        e_ = down(p_)
        cyl(p_, e_, r_ * 0.95, "dark", r2=r_ * 1.25, seg=32)
        flange(e_ - pn * 0.045, -pn, r_ * 0.6, r_ * 1.95, 0.03, 8, "dark", 0.013)
    for e in (-1, 1):
        a, b = sorted((e * 0.036, e * 0.060))
        link(F, ANC, 0.050, (ANC[0] - 0.09, ANC[1]), 0.06, a, b, "dark")
    pin(F, ANC[0], ANC[1], 0.0255, 0.060)
    fbox(F, ANC[0] - 0.24, ANC[0] - 0.075, -0.060, 0.060, ANC[1] - 0.06, ANC[1] + 0.06, "dark")
    JOINTS.append(("thumb", F.p, F.x, F.z, 0.74))
    JOINTS.append(("wrist", W.p, W.y, W.x))
    CUT["handL"] = HCUT
    PIVOT["palmL"] = tuple(W.p)
    flush("palmL")
    # ---- rams
    for k, (a, b) in enumerate(BALLS):
        d = (b - a).normalized()
        r = (0.17 if k == 0 else 0.15) * Z_
        BL, RL, RR = STROKE[k]
        n = "pistonL%d" % k
        ball(a, 0.17, "steel", sub=4)
        cyl(a, a + d * 0.36, 0.075, "steel", seg=32)
        cyl(a + d * 0.31, a + d * BL, r, "ochre", seg=40, bevel=0.008)
        flange(a + d * 0.315, d, r * 0.5, r * 1.18, 0.03, 10, "dark", 0.014)
        cyl(a + d * (BL - 0.11), a + d * BL, r * 1.10, "dark", seg=40, bevel=0.006)
        flange(a + d * (BL - 0.02), d, r * 0.6, r * 1.22, 0.03, 10, "steel", 0.014)
        z_ = d.orthogonal().normalized()
        z_ = (Vector((0, 0, 1)) - d * d.z).normalized()
        for x in (0.42, BL - 0.17):
            cyl(a + d * x + z_ * r * 0.8, a + d * x + z_ * r * 1.35, 0.026, "brass", seg=6)
        tube([a + d * 0.42 + z_ * r * 1.25, a + d * (BL - 0.17) + z_ * r * 1.25], 0.017, "steel", 12)
        CUT[n + "a"] = [(a + d * 0.34, a + d * (BL + 0.1), RR + 0.012, RR + 0.012)]
        flush(n + "a")
        cyl(b - d * RL, b, RR, "chrome", seg=40)
        ball(b, 0.15, "steel", sub=4)
        cyl(b - d * 0.23, b - d * 0.14, RR * 1.12, "dark", seg=6)
        flush(n + "b")
        PIVOT[n + "a"], PIVOT[n + "b"] = tuple(a), tuple(b)


JR = ((0.45, 2.07, 0.68), (-0.60, 2.27, 0.72))
for s in (1, -1):   # in the hull: a round housing the drum turns in, and bolted seats for the balls of the rams
    sh_, ax_ = Vector((3.75, s * 1.62, 2.0)), Vector((0.30, s * 0.94, 0.02)).normalized()
    cyl(sh_ - ax_ * 0.21, sh_ + ax_ * 0.38, 1.09, "steel", seg=72, bevel=0.02)
    flange(sh_ + ax_ * 0.30, ax_, 1.015, 1.20, 0.05, 40, "dark", 0.026)
    q = ax_.orthogonal().normalized()
    for k in range(20):      # webs from the housing to the hull
        a = k * math.pi / 10
        e = q * math.cos(a) + ax_.cross(q) * math.sin(a)
        F = Fr(sh_ + ax_ * 0.30, e, ax_)
        fbox(F, 1.06, 1.19, -0.018, 0.018, -0.30, 0.01, "steel", (1, 0.5), bevel=0.004)
    CUT["body"] += [(sh_ - ax_ * 0.15, sh_ + ax_ * 1.0, 0.925, 0.925), (sh_ + ax_ * 0.20, sh_ + ax_ * 1.0, 1.01, 1.01)]
    for an, x_, of_ in JR:
        a_ = an if s > 0 else math.pi - an
        p0, p1 = surf(x_, a_, 0.10), surf(x_, a_, of_)
        d_ = (p1 - p0).normalized()
        foot(p0, d_, 0.40, 0.07, 10, "dark", 0.030, 8, 0.20)
        cyl(p0 - d_ * 0.2, p1 - d_ * 0.04, 0.20, "dark", seg=40, r2=0.215)
        flange(p1 - d_ * 0.06, d_, 0.15, 0.25, 0.05, 10, "steel", 0.018)
flush("body")
hand((3.75, 1.62, 2.0))
flush("body")
finger()
fram()
wr_ = [j for j in JOINTS if j[0] == "wristram"][0]
wp_ = [j for j in JOINTS if j[0] == "wrist"][0]
L_ = []
for k in range(21):
    R_ = Matrix.Rotation(math.radians(WRIST[0] + (WRIST[1] - WRIST[0]) * k / 20), 3, wp_[2])
    L_.append((wp_[1] + R_ @ (wr_[2] - wp_[1]) - wr_[1]).length)
ram("wram", min(L_), max(L_), 0.056, 0.026, 0.030)
