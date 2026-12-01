# Draws the digging animations on the Mannequin, bare-handed: Dig_TP (seen from outside) and Dig_FP (seen by whoever digs).
# The same strokes at the same moments: one hand reaches up and drives in (at 0.36 of its stroke), rakes down, throws aside; the other half a cycle later.
# Also makes ABP_Mole (the stock graph under OWMoleAnim). Run in the editor:  python Tools/ue_exec.py -f Tools/mole_dig_anim.py
import math
import unreal as E

X, EAL = E.AnimPoseExtensions, E.EditorAssetLibrary
BASE = "/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle"
FPS, N = 60, 54


def V(*a):
    return tuple(float(q) for q in a)


def add(a, b):
    return tuple(p + q for p, q in zip(a, b))


def sub(a, b):
    return tuple(p - q for p, q in zip(a, b))


def mul(a, k):
    return tuple(p * k for p in a)


def dot(a, b):
    return sum(p * q for p, q in zip(a, b))


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def ln(a):
    return math.sqrt(dot(a, a))


def nrm(a):
    return mul(a, 1.0 / max(1e-9, ln(a)))


def qm(a, b):
    return (a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
            a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2])


def qi(a):
    return (-a[0], -a[1], -a[2], a[3])


def qv(q, v):
    u = q[:3]
    t = mul(cross(u, v), 2)
    return add(add(v, mul(t, q[3])), cross(u, t))


def aa(ax, deg):
    s = math.sin(math.radians(deg) / 2)
    return (ax[0] * s, ax[1] * s, ax[2] * s, math.cos(math.radians(deg) / 2))


def frame(d, w):
    """A right-handed frame: along d, w made square to it."""
    d = nrm(d)
    w = nrm(sub(w, mul(d, dot(w, d))))
    return d, w, cross(d, w)


def turn(f0, f1):
    """The rotation that takes one frame to another."""
    m = [[sum(f1[k][i] * f0[k][j] for k in range(3)) for j in range(3)] for i in range(3)]
    t = m[0][0] + m[1][1] + m[2][2]
    if t > 0:
        s = math.sqrt(t + 1) * 2
        return ((m[2][1] - m[1][2]) / s, (m[0][2] - m[2][0]) / s, (m[1][0] - m[0][1]) / s, s / 4)
    i = max(range(3), key=lambda k: m[k][k])
    j, k = (i + 1) % 3, (i + 2) % 3
    s = math.sqrt(max(1e-12, 1 + m[i][i] - m[j][j] - m[k][k])) * 2
    q = [0, 0, 0, 0]
    q[i], q[3], q[j], q[k] = s / 4, (m[k][j] - m[j][k]) / s, (m[j][i] + m[i][j]) / s, (m[k][i] + m[i][k]) / s
    return tuple(q)


def path(keys, p):
    """Smooth and closed, through (when, values)."""
    n = len(keys)
    i = max(k for k in range(n) if keys[k][0] <= p)

    def g(k):
        return keys[k % n][0] + math.floor(k / n), keys[k % n][1]
    (t0, a), (t1, b), (t2, c), (t3, d) = g(i - 1), g(i), g(i + 1), g(i + 2)
    u = (p - t1) / (t2 - t1)
    m1, m2 = mul(sub(c, a), (t2 - t1) / (t2 - t0)), mul(sub(d, b), (t2 - t1) / (t3 - t1))
    h = (2 * u ** 3 - 3 * u * u + 1, u ** 3 - 2 * u * u + u, -2 * u ** 3 + 3 * u * u, u ** 3 - u * u)
    return add(add(mul(b, h[0]), mul(m1, h[1])), add(mul(c, h[2]), mul(m2, h[3])))


P0 = X.get_anim_pose_at_time(EAL.load_asset(BASE), 0.0, E.AnimPoseEvaluationOptions())
NAMES = [str(b) for b in X.get_bone_names(P0)]


def tt(t):
    return (t.translation.x, t.translation.y, t.translation.z), (t.rotation.x, t.rotation.y, t.rotation.z, t.rotation.w)


LOC = {b: tt(X.get_bone_pose(P0, b, E.AnimPoseSpaces.LOCAL)) for b in NAMES}
REF = {b: tt(X.get_bone_pose(P0, b, E.AnimPoseSpaces.WORLD)) for b in NAMES}
PAR = {}
SP = ["root", "pelvis", "spine_01", "spine_02", "spine_03", "spine_04", "spine_05"]
for a, b in zip(SP, SP[1:]):
    PAR[b] = a
for s in "lr":
    PAR["clavicle_" + s] = "spine_05"
    for a, b in (("clavicle", "upperarm"), ("upperarm", "lowerarm"), ("lowerarm", "hand")):
        PAR[b + "_" + s] = a + "_" + s
    for f in ("index", "middle", "ring", "pinky"):
        PAR["%s_metacarpal_%s" % (f, s)] = "hand_" + s
        PAR["%s_01_%s" % (f, s)] = "%s_metacarpal_%s" % (f, s)
        PAR["%s_02_%s" % (f, s)], PAR["%s_03_%s" % (f, s)] = "%s_01_%s" % (f, s), "%s_02_%s" % (f, s)
    PAR["thumb_01_" + s], PAR["thumb_02_" + s], PAR["thumb_03_" + s] = "hand_" + s, "thumb_01_" + s, "thumb_02_" + s

# One stroke of a hand, from the eyes: (outward, forward, up) of the wrist; the way the fingers point; the way the palm looks;
# how far the fingers are hooked.
TP = [(0.00, V(26, 34, -42), V(0.10, 0.95, -0.25), V(-0.55, 0.0, -0.8), V(26)), (0.16, V(20, 36, -12), V(-0.10, 0.85, 0.50), V(-0.25, 0.35, -0.9), V(14)),
      (0.27, V(15, 44, 4), V(-0.15, 0.86, 0.48), V(-0.05, 0.40, -0.9), V(12)), (0.37, V(14, 60, -2), V(-0.05, 0.97, 0.05), V(0.0, -0.1, -1.0), V(26)),
      (0.48, V(17, 58, -20), V(0.05, 0.80, -0.60), V(0.10, -0.60, -0.75), V(40)), (0.62, V(27, 46, -42), V(0.25, 0.45, -0.85), V(0.45, -0.80, -0.35), V(44)),
      (0.76, V(40, 26, -46), V(0.65, 0.30, -0.70), V(0.60, -0.70, 0.20), V(24)), (0.88, V(36, 26, -48), V(0.40, 0.75, -0.50), V(-0.1, -0.35, -0.9), V(18))]
FP = [(0.00, V(23, 42, -27), V(0.0, 0.95, 0.05), V(-0.35, 0.1, -0.9), V(24)), (0.16, V(21, 41, -15), V(-0.15, 0.85, 0.45), V(-0.25, 0.30, -0.9), V(14)),
      (0.27, V(17, 43, -4), V(-0.20, 0.84, 0.48), V(-0.10, 0.40, -0.9), V(12)), (0.37, V(12, 60, -5), V(-0.12, 0.97, 0.16), V(0.0, 0.05, -1.0), V(22)),
      (0.48, V(12, 58, -13), V(-0.05, 0.90, -0.36), V(0.12, -0.45, -0.85), V(36)), (0.62, V(20, 51, -24), V(0.10, 0.75, -0.55), V(0.35, -0.65, -0.6), V(40)),
      (0.76, V(33, 42, -32), V(0.35, 0.75, -0.45), V(0.35, -0.55, -0.6), V(26)), (0.88, V(29, 40, -33), V(0.15, 0.95, -0.20), V(-0.15, -0.15, -0.95), V(18))]
EYE = V(0, 20, 156)


def solve(kind, f):
    keys = [(k[0], k[1] + nrm(k[2]) + nrm(k[3]) + k[4]) for k in (TP if kind == "TP" else FP)]
    ph = f / N
    L = dict(LOC)
    W = {b: REF[b] for b in ("root", "pelvis")}

    def fk(b):
        pp, pq = W[PAR[b]]
        lp, lq = L[b]
        W[b] = (add(pp, qv(pq, lp)), qm(pq, lq))

    def put(b, q):
        L[b] = (L[b][0], qm(qi(W[PAR[b]][1]), q))
        fk(b)
    big = 1.0 if kind == "TP" else 0.35
    # The body goes with the hand that is in the earth.
    tw = math.sin(2 * math.pi * (ph - 0.12)) * -9.0 * big
    nod = 6.0 * big + 3.0 * big * math.cos(4 * math.pi * (ph - 0.40))
    for k, b in enumerate(SP[2:]):
        fk(b)
        w = (0.1, 0.3, 0.3, 0.2, 0.1)[k]
        put(b, qm(qm(aa((0, 0, 1), tw * w), aa((1, 0, 0), -nod * w)), W[b][1]))
    for s, sg in (("l", 1.0), ("r", -1.0)):
        p = (ph + (0.0 if s == "l" else 0.5)) % 1.0
        fl = path(keys, p)

        def M(v):
            return v[0] * sg, v[1], v[2]
        wr, fd, pl, hook = add(EYE, M(fl[:3])), nrm(M(fl[3:6])), M(fl[6:9]), fl[9] - 24
        c, u, lo, h = "clavicle_" + s, "upperarm_" + s, "lowerarm_" + s, "hand_" + s
        fk(c)
        reach, rise = max(0.0, min(1.0, (fl[1] - 30) / 30.0)), max(0.0, min(1.0, (fl[2] + 40) / 44.0))
        put(c, qm(qm(aa((0, 0, 1), 10 * reach * sg), aa((0, 1, 0), -9 * rise * sg)), W[c][1]))
        fk(u); fk(lo); fk(h)
        A = W[u][0]
        l1, l2 = ln(L[lo][0]), ln(L[h][0])
        d = sub(wr, A)
        D = min(ln(d), (l1 + l2) * 0.985)
        dn = nrm(d)
        wr = add(A, mul(dn, D))
        # elbows out and down
        pole = nrm((0.62 * sg, -0.25, -0.75))
        e = nrm(sub(pole, mul(dn, dot(pole, dn))))
        ca = max(-1, min(1, (l1 * l1 + D * D - l2 * l2) / (2 * l1 * D)))
        B = add(A, add(mul(dn, l1 * ca), mul(e, l1 * math.sqrt(1 - ca * ca))))
        r0u, r0l = sub(REF[lo][0], REF[u][0]), sub(REF[h][0], REF[lo][0])
        n0, n1 = nrm(cross(r0u, r0l)), nrm(cross(sub(B, A), sub(wr, B)))
        put(u, qm(turn(frame(r0u, n0), frame(sub(B, A), n1)), REF[u][1]))
        fk(lo)
        put(lo, qm(turn(frame(r0l, n0), frame(sub(wr, B), n1)), REF[lo][1]))
        fk(h)
        f0 = sub(REF["middle_01_" + s][0], REF[h][0])
        l0 = sub(REF["index_01_" + s][0], REF["pinky_01_" + s][0])
        pn0 = frame(f0, cross(nrm(f0), l0))[1]          # out of the palm: the side the curled fingertips are on
        if dot(pn0, sub(REF["middle_03_" + s][0], REF["middle_01_" + s][0])) < 0:
            pn0 = mul(pn0, -1)
        put(h, qm(turn(frame(f0, pn0), frame(fd, pl)), REF[h][1]))
        pnw = frame(fd, pl)[1]
        ax = nrm(cross(fd, pnw))      # about this, fingers turn towards the palm
        for k, fn in enumerate(("index", "middle", "ring", "pinky")):
            fk("%s_metacarpal_%s" % (fn, s))
            for j, base in ((1, 0.35), (2, 0.9), (3, 0.5)):
                b = "%s_0%d_%s" % (fn, j, s)
                fk(b)
                q = qm(aa(ax, (hook - (24, 18, 10)[j - 1]) * base + (hook * 0.25 if j > 1 else 0)), W[b][1])
                if j == 1:
                    q = qm(aa(pnw, (1.5 - k) * 5.0 * sg), q)
                put(b, q)
        for b in ("thumb_01_" + s, "thumb_02_" + s, "thumb_03_" + s):
            fk(b)
    return L


for kind in ("TP", "FP"):
    at = "/Game/Earth/Anim/Dig_" + kind
    a = EAL.load_asset(at) if EAL.does_asset_exist(at) else EAL.duplicate_asset(BASE, at)
    c = a.controller
    c.open_bracket("dig", False)
    c.set_frame_rate(E.FrameRate(FPS, 1), False)
    c.set_number_of_frames(E.FrameNumber(N), False)
    fr = [solve(kind, f % N) for f in range(N + 1)]
    n = 0
    for b in NAMES:
        rs, last = [], None
        for q in fr:
            r = q[b][1]
            if last and dot(last, r) < 0:
                r = mul(r, -1)
            last = r
            rs.append(E.Quat(*r))
        if not a.controller.get_model_interface().is_valid_bone_track_name(b) if hasattr(c, "get_model_interface") and hasattr(c.get_model_interface(), "is_valid_bone_track_name") else False:
            c.add_bone_curve(b, False)
        if c.set_bone_track_keys(b, [E.Vector(*q[b][0]) for q in fr], rs, [E.Vector(1, 1, 1)] * (N + 1), False):
            n += 1
    c.close_bracket(False)
    EAL.save_asset(at)
    print(kind, "tracks", n, "of", len(NAMES), "length", a.get_play_length())
B_ = "/Game/Earth/Anim/ABP_Mole"
if not EAL.does_asset_exist(B_):
    bp = EAL.duplicate_asset("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed", B_)
    E.BlueprintEditorLibrary.reparent_blueprint(bp, E.load_class(None, "/Script/UE5Game.OWMoleAnim"))
    E.BlueprintEditorLibrary.compile_blueprint(bp)
    EAL.save_asset(B_)
    print("ABP", E.BlueprintEditorLibrary.get_blueprint_parent_class(bp))
