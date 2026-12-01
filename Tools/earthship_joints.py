# Run by earthship_export.py inside its namespace: the room every moving joint needs, worked out from the same motion as
# AOWEarthship::Hands, and taken out of the parts around it (CUT).
from mathutils import Matrix, Quaternion

AXL = Vector((0.30, 0.94, 0.02)).normalized()       # upper arm's axis, left hand
S1L = Vector(PIVOT["handL"])
MIR = lambda p: Vector((p[0], -p[1], p[2]))


def sstep(x):
    x = min(1, max(0, x))
    return x * x * (3 - 2 * x)


def stroke(P, Am, i1, i2):
    """(hand, drum) rotations of the left arm, as in AOWEarthship::Hands. A turn by t about a there is a turn by -t about
    the mirrored a here."""
    Pw = sstep(P / 0.58) if P < 0.58 else 1 - sstep((P - 0.58) / 0.42)
    Yaw = (-11 + 54 * Pw) * Am + (4 + 1.2 * i1) * (1 - Am)
    Tw = (16 - 46 * Pw) * Am + 1.4 * i2 * (1 - Am)
    Li = (math.sin((P - 0.58) / 0.42 * math.pi) * 11 if P >= 0.58 else 0) * Am
    q = lambda a, t: Quaternion(a, math.radians(t)).to_matrix()
    D = q(AXL, Tw)          # there: mirrored axis, angle -Tw
    # there: yaw -Yaw about +z, lift +Li about x
    return q((0, 0, 1), Yaw) @ q((1, 0, 0), -Li) @ D, D


def grip(P, Am):
    """-1 open .. 1 closed, for the fingers and the wrist: they close on the earth as the arm sweeps, and open on the way back."""
    return (math.sin(P / 0.58 * math.pi) if P < 0.58 else -0.85 * math.sin((P - 0.58) / 0.42 * math.pi)) * Am


GRIPS = [grip(k / 40, am) for am in (1, 0.8, 0.6, 0.4, 0.2) for k in range(40)] + [0.0, 0.0, 0.0, 0.0]
ang = lambda g, lo, hi: g * hi if g > 0 else -g * lo
POSES = [stroke(k / 40, am, 0, 0) for am in (1, 0.8, 0.6, 0.4, 0.2) for k in range(40)] + [stroke(0, 0, a, b) for a in (-1, 1) for b in (-1, 1)]


def spread(dirs, n=70):
    """A few directions standing for all of them."""
    out = [dirs[0]]
    while len(out) < min(n, len(dirs)):
        d, w = max(((x, min(x.angle(y, 0) for y in out)) for x in dirs), key=lambda z: z[1])
        if w < math.radians(0.8):
            break
        out.append(d)
    return out


CUT["shoulderL"] = [(S1L, S1L, 0.478, 0.478)]
AD = (Vector([j for j in JOINTS if j[0] == "wrist"][0][1]) - S1L).normalized()
for d in spread([dr.transposed() @ ha @ AD for ha, dr in POSES]):
    CUT["shoulderL"].append((S1L, S1L + d * 0.60, 0.245, 0.245))
CUT["shoulderR"] = [(MIR(a), MIR(b), r, q) for a, b, r, q in CUT["shoulderL"]]
for k in (0, 1):
    n = "pistonL%d" % k
    A, B = Vector(PIVOT[n + "a"]), Vector(PIVOT[n + "b"])
    ends = [S1L + ha @ (B - S1L) for ha, _ in POSES]
    L = [(e - A).length for e in ends]
    BL, RL, RR = STROKE[k]
    print("STROKE", k, "length", round(min(L), 3), round((B - A).length, 3), round(max(L), 3), "swing", round(max(math.degrees((e - A).angle(B - A)) for e in ends), 1),
          "rod end from barrel floor", round(min(L) - RL - 0.34, 3), "left in the bore", round(BL + RL - max(L), 3), "gland to ball", round(min(L) - BL - 0.15, 3))
    print("PIVOTS", n, [round(c, 4) for c in A], [round(c, 4) for c in B])
    c = [(A, A, 0.185, 0.185)]
    for d in spread([(e - A).normalized() for e in ends], 40):
        c += [(A, A + d * 0.4, 0.09, 0.09)]
    CUT["body"] += c + [(MIR(a), MIR(b), r, q) for a, b, r, q in c]
    CUT["handL"] += [(B, B, 0.163, 0.163)]
    for d in spread([(ha.transposed() @ (A - e)).normalized() for (ha, _), e in zip(POSES, ends)], 40):
        CUT["handL"] += [(B, B + d * 0.6, RR + 0.024, RR + 0.024)]
    CUT["pistonR%da" % k] = [(MIR(a), MIR(b), r, q) for a, b, r, q in CUT[n + "a"]]
CUT["handR"] = [(MIR(a), MIR(b), r, q) for a, b, r, q in CUT["handL"]]
