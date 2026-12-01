# Same bending as AOWEarthship::Petals; counts faces of neighbouring petals (and petal/hull) that cross, from shut to open.
import os, sys, math
src = open('D:/GameDev/UE5Game/Tools/earthship_export.py', encoding='utf-8').read()
i = src.index('info = {}\nONLY')
sys.argv = ['x', '--', 'D:/GameDev/UE5Game/Art/Earthship/export']
g = {'__name__': 'x', '__file__': 'D:/GameDev/UE5Game/Tools/earthship_export.py'}
exec(compile(src[:i], 'x', 'exec'), g)
import bpy
from mathutils import Vector, Matrix
from mathutils.bvhtree import BVHTree
dg = bpy.context.evaluated_depsgraph_get()


def tree(objs):
    V, F = [], []
    for o in objs:
        me = o.evaluated_get(dg).to_mesh()
        n = len(V)
        V += [o.matrix_world @ v.co for v in me.vertices]
        F += [tuple(n + k for k in p.vertices) for p in me.polygons]
    return V, F


def solid_(p):
    g['only'](g['PARTS'][p])
    bpy.ops.object.convert(target='MESH')
    o, _ = g['weld'](list(bpy.context.selected_objects), p)
    import bmesh as _b
    bm_ = _b.new(); bm_.from_mesh(o.data); _b.ops.triangulate(bm_, faces=bm_.faces); bm_.to_mesh(o.data); bm_.free()
    return [v.co.copy() for v in o.data.vertices], [tuple(q.vertices) for q in o.data.polygons]


V0, F0 = solid_('petal')
Bv, Bf = solid_('body')
body = BVHTree.FromPolygons(Bv, Bf)
FLIP = False
Rv, Rf = solid_('proot')
Hv, Hf = tree(g['PARTS']['hatch'])
Wv, Wf = tree(g['PARTS']['rampwheelout'] + g['PARTS']['rollL'] + g['PARTS']['rollR'] + g['PARTS']['swingL'] + g['PARTS']['swingR'])
wheel = BVHTree.FromPolygons(Wv, Wf)
Cv, Cf = tree(g['PARTS']['cabin'])
cab = BVHTree.FromPolygons(Cv, Cf)
PX, PZ, PR, PL, NS = -6.13, 2.42, 1.36, 2.6, 48
ss = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(min(1, max(0, (x - a) / (b - a))))
prof = lambda u: 0.045 + (PR - 0.045) * max(0, 1 - u * u) ** 0.92


def down(a, b, x):   # FMath::SmoothStep with a > b
    return 1 - ss(b, a, x)


def lay(gz, sl, p0=.74):
    """gz: ground height at the hinge (ship frame, m), sl: slope of the ground going aft."""
    G = lambda x: PZ - (gz + sl * x) - .04
    P, th = [0.0, PR], []
    for j in range(NS):
        dx, dy = PL / NS, prof((j + 1) / NS) - prof(j / NS)
        gs, h = math.atan2(G(P[0] + .12) - G(P[0]), .12), G(P[0]) - P[1]
        ph = min(max(gs + h * 4.5, gs - .7), max(p0, gs))
        th.append(ph - math.atan2(dy, dx))
        n = math.hypot(dx, dy)
        P = [P[0] + math.cos(ph) * n, P[1] + math.sin(ph) * n]
    return th


TH0 = {}


def pose(k, A, RP):
    Un, Op = ss(0, .48, A), ss(.48, 1, A)
    path, th = None, []
    rig = 7
    for j in range(NS):
        u, u1 = j / NS, (j + 1) / NS
        um = (u + u1) / 2
        dx, dy = PL / NS, prof(u1) - prof(u)
        be = math.atan2(-dy, dx)
        b0 = math.atan2(dy, dx)
        w = RP[j] if k == 3 else max(0, (0.82 if k in (2, 4) else 1.04) - b0 - BEND[k] * ss(.1, .6, um))
        t = (th[0] if 0 < j < rig else w * Op)
        if path is None:
            ch, sh = math.cos(t), math.sin(t)
            path = [(.02 + (-.02 * ch + .09 * sh), PR + .09 + (-.02 * sh - .09 * ch))]
        th.append(t)
        c, n = math.cos(t), math.sin(t)
        path.append((path[-1][0] + dx * c - dy * n, path[-1][1] + dx * n + dy * c))
    th.append(th[-1])
    TH0[k] = th[0]
    out = []
    for p in V0:
        u = min(1, max(0, (PX - p.x) / PL))
        f = u * NS
        j = min(NS - 1, int(f))
        fr = f - j
        x, y = (path[j][q] + (path[j + 1][q] - path[j][q]) * fr for q in (0, 1))
        t = th[j] + (th[j + 1] - th[j]) * fr
        nz = p.z - PZ - prof(u)
        q = Vector((-(x - nz * math.sin(t)), p.y, y + nz * math.cos(t)))
        if k == 3:
            R0 = max(.06, prof(u)); zz = p.z - PZ; fl = Op * ss(.15, .42, u); nf = math.hypot(p.y, zz) - R0
            q = q.lerp(Vector((-(x - nf * math.sin(t)), math.atan2(p.y, max(.01, zz)) * R0, y + nf * math.cos(t))), fl)
        q = Matrix.Rotation(math.radians(75) * max(0, (u - .14) / .86) ** 2 * (1 - Un) + math.radians(60 * k), 3, 'X') @ q
        out.append(q + Vector((PX, 0, PZ)))
    return out


bad = 0
import random
random.seed(3)
CASES = [(lay(-1.2, .3, 1.38), [0] * 6), (lay(-1.0, 0, 1.2), [0] * 6)] + [(lay(z, s), [0] * 6) for z, s in ((0.0, 0), (.25, 0), (.5, 0), (.2, .25), (.2, -.25))] + [(lay(.3, 0), [random.choice((0, .5, 1, 2, 3)) for _ in range(6)]) for _ in range(5)] + [(lay(1.0, 0), [3] * 6)]
for RP, BEND in CASES:
    for A in [0, .1, .2, .3, .4, .48, .55, .6, .65, .7, .75, .8, .85, .9, .95, 1]:
        t = [BVHTree.FromPolygons(pose(k, A, RP), F0) for k in range(6)]
        n = [len(t[k].overlap(t[(k + 1) % 6])) for k in range(6)]
        b = [len(t[k].overlap(body)) for k in range(6)]
        w = sum(len(x.overlap(wheel)) for x in t)
        rt = []
        for k in range(6):
            Rr = Matrix.Rotation(math.radians(60 * k), 3, 'X') @ Matrix.Rotation(-TH0[k] if FLIP else TH0[k], 3, 'Y')
            hp = Vector((PX - .02, 0, PZ)) + Matrix.Rotation(math.radians(60 * k), 3, 'X') @ Vector((0, 0, PR + .09))
            rt.append(BVHTree.FromPolygons([hp + Matrix.Rotation(math.radians(60 * k), 3, 'X') @ (Matrix.Rotation(TH0[k], 3, 'Y') @ Vector((-v.x, v.y, v.z))) for v in Rv], Rf))
        hg = [(k, q, len(rt[k].overlap(x))) for k in range(6) for q, x in (('own', t[k]), ('next', t[(k + 1) % 6]), ('prev', t[k - 1]), ('hull', body), ('cabin', cab))]
        hg = [h for h in hg if h[2]]
        if hg:
            print('HINGE', 'open', A, hg[:8])
        w += sum(h[2] for h in hg)
        c = sum(len(x.overlap(cab)) for x in t)
        bad += sum(n) + sum(b) + w + c
        print('PETAL ramp', 'open', A, 'between', n, 'hull', b, 'wheel', w, 'cabin', c, flush=True)
h0 = Vector((-5.83, 0.60, 2.36))
for d in range(0, 89, 8):
    R = Matrix.Rotation(math.radians(d), 3, 'Z')
    v = [h0 + R @ (p - h0) for p in Hv]
    h = BVHTree.FromPolygons(v, Hf)
    print('HATCH', d, 'cabin', len(h.overlap(cab)), 'hull', len(h.overlap(body)))
print('CABIN/HULL', len(cab.overlap(body)))
print('TOTAL', bad)
