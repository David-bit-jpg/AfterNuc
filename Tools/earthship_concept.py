# Bionic soil-ship ("earthship"), modelled on a mole: run with
#   blender -b -P Tools/earthship_concept.py -- <out_dir> <shots, e.g. hero,dive,hand,soil>
# Everything is real geometry in metres, +X forward, so the approved version can be exported to the game.
import math
import os
import random
import sys

import bmesh
import bpy
from mathutils import Euler, Matrix, Vector, noise

ARG = sys.argv[sys.argv.index("--") + 1:]
OUT, SHOTS = ARG[0], ARG[1].split(",")
random.seed(4)
bpy.ops.wm.read_factory_settings(use_empty=True)
S = bpy.context.scene


# ---- materials --------------------------------------------------------------------------------------------------
DENSITY = 1.0   # how fine the grain of the procedural metals is


def metal(name, paint, rust=0.5, rough=0.5, metallic=0.75):
    """Layered like the real thing: sheet steel, paint that chips on the edges, rust that grows out of seams and runs
    down in streaks, grime in the corners, dust on what faces up. Bare metals (metallic >= 0.85) have no paint."""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    n, l = m.node_tree.nodes, m.node_tree.links
    b = n["Principled BSDF"]
    tc = n.new("ShaderNodeTexCoord")
    K = DENSITY
    bare = metallic >= 0.85

    def ns(scale, detail=8, dist=0.0, st=None, rg=0.6):
        t = n.new("ShaderNodeTexNoise")
        t.inputs["Scale"].default_value, t.inputs["Detail"].default_value, t.inputs["Distortion"].default_value, t.inputs["Roughness"].default_value = scale * K, detail, dist, rg
        if st:
            mp = n.new("ShaderNodeMapping")
            mp.inputs["Scale"].default_value = st
            l.new(tc.outputs["Object"], mp.inputs["Vector"])
            l.new(mp.outputs[0], t.inputs["Vector"])
        else:
            l.new(tc.outputs["Object"], t.inputs["Vector"])
        return t.outputs["Fac"]

    def ramp(src, a, c, va=0.0, vb=1.0):
        r = n.new("ShaderNodeMapRange")
        r.clamp = True
        for k, x in zip(("From Min", "From Max", "To Min", "To Max"), (a, c, va, vb)):
            r.inputs[k].default_value = x
        l.new(src, r.inputs["Value"])
        return r.outputs[0]

    def op(kind, a, c, clamp=False):
        x = n.new("ShaderNodeMath")
        x.operation, x.use_clamp = kind, clamp
        for k, q in enumerate((a, c)):
            if isinstance(q, (int, float)):
                x.inputs[k].default_value = q
            else:
                l.new(q, x.inputs[k])
        return x.outputs[0]

    def mix(a, c, f):
        x = n.new("ShaderNodeMix")
        x.data_type = "RGBA"
        if isinstance(f, (int, float)):
            x.inputs[0].default_value = f
        else:
            l.new(f, x.inputs[0])
        for q, k in ((a, 6), (c, 7)):
            if isinstance(q, tuple):
                x.inputs[k].default_value = q if len(q) == 4 else q + (1,)
            else:
                l.new(q, x.inputs[k])
        return x.outputs[2]

    geo = n.new("ShaderNodeNewGeometry")
    bv = n.new("ShaderNodeBevel")
    bv.samples = 4
    bv.inputs["Radius"].default_value = 0.030 / max(0.6, K ** 0.8)
    dt = n.new("ShaderNodeVectorMath")
    dt.operation = "DOT_PRODUCT"
    l.new(bv.outputs[0], dt.inputs[0])
    l.new(geo.outputs["True Normal"], dt.inputs[1])
    edge = ramp(dt.outputs["Value"], 0.995, 0.80)
    ao = n.new("ShaderNodeAmbientOcclusion")
    ao.samples = 4
    ao.inputs["Distance"].default_value = 0.22 / max(0.7, K ** 0.6)
    crev = ramp(ao.outputs["AO"], 0.85, 0.25)
    fine, mid, big = ns(34, 10), ns(7, 10, 0.4), ns(1.1, 5)
    streak = op("MULTIPLY", ramp(ns(5.0, 8, 0.2, (1.6, 1.6, 0.14)), 0.50, 0.72), ramp(big, 0.35, 0.65))
    chip = ramp(op("ADD", op("MULTIPLY", edge, 1.05), op("MULTIPLY", op("SUBTRACT", mid, 0.5), 1.9)), 0.52, 0.64)
    scuff = ramp(op("ADD", ns(11, 12, 0.8, None, 0.72), op("MULTIPLY", big, 0.35)), 0.84 - 0.10 * rust, 0.90 - 0.10 * rust)
    expo = op("MAXIMUM", chip, scuff)       # where the paint is gone
    rsum = op("ADD", op("ADD", op("MULTIPLY", crev, 0.45), op("MULTIPLY", streak, 0.42)), op("ADD", op("MULTIPLY", expo, 0.55), op("MULTIPLY", op("SUBTRACT", mid, 0.5), 0.9)))
    rmask = ramp(rsum, 0.60 - 0.42 * rust, 1.00 - 0.42 * rust)
    tone = mix(tuple(c * 0.72 for c in paint), tuple(min(1, c * 1.10) for c in paint), ramp(big, 0.3, 0.7))
    tone = mix(tone, tuple(min(1, c * 1.35 + 0.02) for c in paint), op("MULTIPLY", ramp(fine, 0.45, 0.75), 0.35))   # chalking
    rc = mix((0.030, 0.012, 0.007), (0.115, 0.040, 0.014), ramp(mid, 0.35, 0.62))
    rc = mix(rc, (0.23, 0.090, 0.030), ramp(fine, 0.55, 0.78))
    col = tone
    if not bare:
        col = mix(col, (0.20, 0.19, 0.18), expo)
    col = mix(col, (0.10, 0.042, 0.018), op("MULTIPLY", streak, 0.55 * rust + 0.12))   # the stain below the rust
    col = mix(col, rc, rmask)
    col = mix(col, (0.012, 0.009, 0.006), op("MULTIPLY", crev, 0.72))
    sep = n.new("ShaderNodeSeparateXYZ")
    l.new(geo.outputs["Normal"], sep.inputs[0])
    dust = op("MULTIPLY", ramp(sep.outputs["Z"], 0.35, 0.95), ramp(op("ADD", mid, op("MULTIPLY", crev, 0.5)), 0.38, 0.85))
    col = mix(col, (0.155, 0.098, 0.056), op("MULTIPLY", dust, 0.55))
    l.new(col, b.inputs["Base Color"])
    base_r = ramp(fine, 0.3, 0.7, rough - 0.10, rough + 0.12)
    ro = mix(base_r, (0.36,) * 3, expo if not bare else 0.0)
    ro = mix(ro, (0.92,) * 3, rmask)
    ro = mix(ro, (0.95,) * 3, op("MULTIPLY", dust, 0.7))
    ro = mix(ro, (0.8,) * 3, op("MULTIPLY", crev, 0.5))
    l.new(ro, b.inputs["Roughness"])
    me = mix((0.95,) * 3 if bare else (0.0,) * 3, (0.9,) * 3, expo if not bare else 0.0)
    me = mix(me, (0.0,) * 3, rmask)
    me = mix(me, (0.0,) * 3, op("MULTIPLY", dust, 0.7))
    l.new(me, b.inputs["Metallic"])
    ht = op("ADD", op("MULTIPLY", rmask, 0.55), op("ADD", op("MULTIPLY", op("MULTIPLY", fine, rmask), 0.9), op("ADD", op("MULTIPLY", expo, -0.35), op("MULTIPLY", big, 0.5))))
    ht = op("ADD", ht, op("MULTIPLY", ns(60, 4), 0.16))
    bump = n.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value, bump.inputs["Distance"].default_value = 0.55, 0.010 / max(0.7, K ** 0.5)
    l.new(ht, bump.inputs["Height"])
    l.new(bump.outputs["Normal"], b.inputs["Normal"])
    return m


def plain(name, c, rough=0.8, metallic=0.0, emit=None, strength=0.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = c + (1,)
    b.inputs["Roughness"].default_value, b.inputs["Metallic"].default_value = rough, metallic
    if emit:
        b.inputs["Emission Color"].default_value, b.inputs["Emission Strength"].default_value = emit + (1,), strength
    return m


M = dict(hull=metal("hull", (0.066, 0.063, 0.057), 0.85, 0.58, 0.6), ochre=metal("ochre", (0.175, 0.112, 0.050), 1.0, 0.6), red=metal("red", (0.115, 0.036, 0.026), 1.0, 0.6),
         teal=metal("teal", (0.060, 0.080, 0.074), 0.95, 0.6), dark=metal("dark", (0.05, 0.048, 0.045), 0.35, 0.45), steel=metal("steel", (0.17, 0.16, 0.145), 0.45, 0.45, 0.9),
         claw=metal("claw", (0.30, 0.27, 0.23), 0.25, 0.28, 1.0), brass=metal("brass", (0.30, 0.18, 0.06), 0.3, 0.38, 1.0),
         chrome=plain("chrome", (0.75, 0.73, 0.7), 0.12, 1.0), rubber=plain("rubber", (0.02, 0.018, 0.016), 0.7), cloth=plain("cloth", (0.35, 0.24, 0.15), 0.95),
         canvas=plain("canvas", (0.25, 0.23, 0.15), 0.95), warm=plain("warm", (1, 0.6, 0.25), 0.3, 0, (1.0, 0.50, 0.16), 9.0),
         cyan=plain("cyan", (0.2, 0.9, 0.9), 0.3, 0, (0.15, 0.95, 0.85), 14.0), lamp=plain("lamp", (1, 0.9, 0.7), 0.3, 0, (1.0, 0.82, 0.55), 30.0),
         wood=plain("wood", (0.16, 0.085, 0.04), 0.85), dial=plain("dial", (0.75, 0.66, 0.45), 0.5, 0, (1.0, 0.75, 0.4), 0.6), leather=plain("leather", (0.10, 0.035, 0.018), 0.6))
SHIP = bpy.data.objects.new("ship", None)
S.collection.objects.link(SHIP)


def obj(name, verts, faces, mat, parent=SHIP, bevel=0.0, smooth=True, solid=0.0):
    me = bpy.data.meshes.new(name)
    me.from_pydata([tuple(v) for v in verts], [], faces)
    me.update()
    o = bpy.data.objects.new(name, me)
    S.collection.objects.link(o)
    o.parent = parent
    me.materials.append(M[mat] if isinstance(mat, str) else mat)
    if solid:
        bm = bmesh.new()   # a band that runs right round is one band: no seam left in it
        bm.from_mesh(me)
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-6)
        bm.to_mesh(me)
        bm.free()
        s = o.modifiers.new("s", "SOLIDIFY")
        s.thickness, s.offset = solid, 1
    if bevel:
        b = o.modifiers.new("b", "BEVEL")
        b.width, b.segments, b.limit_method = bevel, 2, "ANGLE"
    if smooth:
        for p in me.polygons:
            p.use_smooth = True
        if bevel or solid:
            o.modifiers.new("w", "WEIGHTED_NORMAL")
    return o


def bm_obj(name, fn, mat, mw=Matrix(), parent=SHIP, bevel=0.0, smooth=True):
    bm = bmesh.new()
    fn(bm)
    bm.transform(mw)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new(name, me)
    S.collection.objects.link(o)
    o.parent = parent
    me.materials.append(M[mat])
    if bevel:
        b = o.modifiers.new("b", "BEVEL")
        b.width, b.segments, b.limit_method = bevel, 2, "ANGLE"
    for p in me.polygons:
        p.use_smooth = smooth and len(p.vertices) < 10
    return o


def at(p, d=(0, 0, 1), s=(1, 1, 1)):
    q = Vector((0, 0, 1)).rotation_difference(Vector(d).normalized())
    return Matrix.Translation(Vector(p)) @ q.to_matrix().to_4x4() @ Matrix.Diagonal(Vector(s)).to_4x4()


def box(p, size, mat, rot=(0, 0, 0), bevel=0.02, parent=SHIP):
    return bm_obj("box", lambda b: bmesh.ops.create_cube(b, size=1), mat, Matrix.Translation(Vector(p)) @ Euler(rot).to_matrix().to_4x4() @ Matrix.Diagonal(Vector(size)).to_4x4(), parent, bevel, False)


def cyl(a, b, r, mat, r2=None, seg=20, parent=SHIP, bevel=0.0):
    a, b = Vector(a), Vector(b)
    d = b - a
    return bm_obj("cyl", lambda m: bmesh.ops.create_cone(m, cap_ends=True, segments=seg, radius1=r, radius2=r if r2 is None else r2, depth=d.length), mat, at((a + b) / 2, d), parent, bevel)


def ball(p, r, mat, s=(1, 1, 1), parent=SHIP, sub=3):
    return bm_obj("ball", lambda m: bmesh.ops.create_icosphere(m, subdivisions=sub, radius=r), mat, Matrix.Translation(Vector(p)) @ Matrix.Diagonal(Vector(s)).to_4x4(), parent)


def tube(pts, radii, mat, seg=10, parent=SHIP, flat=1.0):
    pts = [Vector(p) for p in pts]
    if not isinstance(radii, (list, tuple)):
        radii = [radii] * len(pts)
    v, f = [], []
    ref = Vector((0, 0, 1))
    for i, p in enumerate(pts):
        t = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
        side = t.cross(ref)
        side = side.normalized() if side.length > 1e-3 else Vector((0, 1, 0))
        if flat == 1.0 and i:      # a round tube carries its frame along: no pinch where it turns through the vertical
            s_ = was_ - t * was_.dot(t)
            side = s_.normalized() if s_.length > 1e-4 else side
        was_ = side
        up = side.cross(t)
        for k in range(seg):
            a = 2 * math.pi * k / seg
            v.append(p + (side * math.cos(a) + up * math.sin(a) * flat) * radii[i])
    for i in range(len(pts) - 1):
        for k in range(seg):
            a, b = i * seg + k, i * seg + (k + 1) % seg
            f.append((a, b, b + seg, a + seg))
    f.append(tuple(reversed(range(seg))))
    f.append(tuple(range((len(pts) - 1) * seg, len(pts) * seg)))
    return obj("tube", v, f, mat, parent)


def ring(p, d, R, r, mat, parent=SHIP, seg=36):
    v, f = [], []
    for i in range(seg):
        a = 2 * math.pi * i / seg
        for k in range(8):
            b = 2 * math.pi * k / 8
            v.append(((R + r * math.cos(b)) * math.cos(a), (R + r * math.cos(b)) * math.sin(a), r * math.sin(b)))
    for i in range(seg):
        for k in range(8):
            f.append((i * 8 + k, ((i + 1) % seg) * 8 + k, ((i + 1) % seg) * 8 + (k + 1) % 8, i * 8 + (k + 1) % 8))
    m = at(p, d)
    return obj("ring", [m @ Vector(q) for q in v], f, mat, parent)


BOLTS = []


def bolt(p, d, r=0.035):
    BOLTS.append((Vector(p), Vector(d).normalized(), r))


# ---- hull -------------------------------------------------------------------------------------------------------
PROF = [(7.3, 0.30), (6.9, 0.62), (6.2, 1.02), (5.3, 1.45), (4.2, 1.85), (2.8, 2.15), (1.0, 2.30), (-1.0, 2.32), (-3.0, 2.22), (-4.4, 2.04), (-5.3, 1.80), (-6.05, 1.56)]
CZ = 2.35


def rad(x):
    for (a, ra), (b, rb) in zip(PROF, PROF[1:]):
        if a >= x >= b:
            t = (a - x) / (a - b)
            t = t * t * (3 - 2 * t) * 0.5 + t * 0.5
            return ra + (rb - ra) * t
    return PROF[0][1] if x > PROF[0][0] else PROF[-1][1]


def surf(x, a, off=0.0):
    x = max(x, -6.05)
    r, e = rad(x), 2 / 2.35
    c, s = math.cos(a), math.sin(a)
    y = math.copysign(abs(c) ** e, c) * (r + off)
    z = math.copysign(abs(s) ** e, s) * (r * (0.92 if s > 0 else 0.82) + off)
    return Vector((x, y, CZ + z + 0.12 * max(0, (2 - abs(x)) / 2) - (0.25 * max(0, (x - 4.5) / 2.8) ** 1.5)))


def nrm(x, a):
    e = 0.02
    return ((surf(x, a + e) - surf(x, a - e)).cross(surf(x + e, a) - surf(x - e, a))).normalized() * (1 if True else -1)


def outward(x, a):
    n = nrm(x, a)
    return n if n.dot(surf(x, a) - Vector((x, 0, CZ))) > 0 else -n


# inner skin: what shows between and under the plates
v, f, NX, NA = [], [], 60, 56
for i in range(NX + 1):
    for k in range(NA):
        v.append(surf(7.3 - 13.35 * i / NX, 2 * math.pi * k / NA, -0.10))
for i in range(NX):
    for k in range(NA):
        f.append((i * NA + k, i * NA + (k + 1) % NA, (i + 1) * NA + (k + 1) % NA, (i + 1) * NA + k))
obj("skin", v, f, "dark", solid=0.02)

PORT = [(2.35, 0.20), (0.85, 0.20), (-0.75, 0.20), (-2.35, 0.20)]
x, band = 6.75, 0
while x > -5.75:
    L = 0.5 + 0.22 * min(1, rad(x) / 2)
    n = 8 if rad(x) < 0.9 else 12 if rad(x) < 1.6 else 18
    off = (band % 2) * math.pi / n
    for k in range(n):
        a0, a1 = 2 * math.pi * (k + 0.04) / n + off, 2 * math.pi * (k + 0.96) / n + off
        am = (a0 + a1) / 2
        side = math.atan2(math.sin(am), abs(math.cos(am)))
        if any(abs(x - L * 0.5 - px) < 0.55 and abs(side - pa) < 0.24 for px, pa in PORT):
            continue
        lost = random.random() < 0.035 and -4 < x < 4
        if lost:
            for q in range(3):
                lo_ = [surf(x - 0.05 - q * 0.2, a0 + (a1 - a0) * t / 4, -0.03) for t in range(5)]
                tube(lo_, 0.035, random.choice(["brass", "rubber", "steel"]))
                for u_, w_ in ((0, 1), (4, 3)):
                    d_ = (lo_[w_] - lo_[u_]).normalized()
                    cyl(lo_[u_] - d_ * 0.03, lo_[u_] + d_ * 0.06, 0.058, "dark", seg=6)
                    cyl(lo_[u_] + d_ * 0.05, lo_[u_] + d_ * 0.09, 0.047, "brass", seg=20)
                    cyl(lo_[u_] + d_ * 0.015, lo_[u_] + d_ * 0.015 + (surf(x - 0.05 - q * 0.2, a0, -0.14) - surf(x - 0.05 - q * 0.2, a0, -0.03)), 0.032, "dark", seg=12)
            continue
        # scales lie like fur: the rear edge stands proud, so earth slides along them going forward
        vv, ff, nu, nv = [], [], 5, 4
        lift, skew = random.uniform(-0.008, 0.02), random.uniform(-0.02, 0.02)
        for iu in range(nu + 1):
            for iv in range(nv + 1):
                tt = iu / nu
                trim = 0.10 * max(0, tt - 0.75) * abs(iv / nv - 0.5) * 8
                vv.append(surf(x - L * 1.28 * tt + trim + skew * iv / nv, a0 + (a1 - a0) * iv / nv, 0.005 + 0.10 * tt + lift * tt))
        for iu in range(nu):
            for iv in range(nv):
                p = iu * (nv + 1) + iv
                ff.append((p, p + 1, p + nv + 2, p + nv + 1))
        r = random.random()
        mat = "hull" if r < 0.80 else "dark" if r < 0.90 else "teal" if r < 0.95 else "ochre" if r < 0.985 else "red"
        if abs(side) < 0.16 and -4.2 < x < 3.6 and r < 0.35:
            mat = "ochre"   # a faded stripe along the flank
        obj("plate", vv, ff, mat, solid=0.035, bevel=0.012)
        for iv in (0.5, 1.5, 2.5, 3.5):
            a = a0 + (a1 - a0) * iv / nv
            bolt(surf(x - L * 1.1, a, 0.094 + lift), outward(x - L * 1.1, a), 0.026)
        if n == 18:
            for t in (0.35, 0.7):
                for a in (a0 + 0.02, a1 - 0.02):
                    bolt(surf(x - L * 1.28 * t, a, 0.010 + 0.10 * t), outward(x, a), 0.018)
        if random.random() < 0.06:
            p, d = surf(x - L * 0.7, am, 0.12), outward(x - L * 0.7, am)
            q = Vector((1, 0, 0)).cross(d).normalized()
            t = d.cross(q)
            w, h = random.uniform(0.14, 0.24), random.uniform(0.12, 0.2)
            obj("patch", [p + q * w + t * h, p - q * w + t * h, p - q * w - t * h, p + q * w - t * h], [(0, 1, 2, 3)], random.choice(["steel", "red", "teal", "ochre"]), solid=0.02, bevel=0.006)
            for sx in (-0.8, 0.8):
                for sy in (-0.75, 0.75):
                    bolt(p + q * w * sx + t * h * sy + d * 0.03, d, 0.02)
    x -= L
    band += 1

# ribs of the frame, showing where the plates part
for rx in (4.75, -4.05):
    pts = [surf(rx, 2 * math.pi * k / 48, 0.16) for k in range(49)]
    tube(pts, 0.085, "steel", 8)
    for k in range(0, 48, 2):      # held to the hull by strapped saddles, two bolts a side
        a = 2 * math.pi * (k + 0.5) / 48
        n_ = outward(rx, a)
        F_ = Fr(surf(rx, a, 0.16), (1, 0, 0), n_)
        fbox(F_, -0.20, 0.20, -0.055, 0.055, -0.14, -0.015, "dark", bevel=0.005)
        fbox(F_, -0.105, 0.105, -0.045, 0.045, -0.03, 0.100, "dark", bevel=0.012)
        for e in (-1, 1):
            bolt(F_(e * 0.155, 0, -0.008), n_, 0.024)

# portholes: people live in here
for px, pa in PORT:
    for s in (1, -1):
        a = pa if s > 0 else math.pi - pa
        p, d = surf(px, a, 0.02), outward(px, a)
        ring(p + d * 0.10, d, 0.36, 0.085, "brass")
        ring(p + d * 0.03, d, 0.46, 0.06, "dark")
        bm_obj("glass", lambda b: bmesh.ops.create_cone(b, cap_ends=True, segments=32, radius1=0.33, radius2=0.33, depth=0.03), "warm", at(p + d * 0.06, d))
        q = Vector((1, 0, 0)) - d * d.x
        q.normalize()
        t = d.cross(q)
        for w, h in ((q, t), (t, q)):
            cyl(p + d * 0.1 - w * 0.33, p + d * 0.1 + w * 0.33, 0.018, "dark", seg=8)
        for k in range(12):
            an = k * math.pi / 6
            bolt(p + d * 0.14 + (q * math.cos(an) + t * math.sin(an)) * 0.45, d, 0.03)
        # an eyelid of plate above each
        tube([p + d * 0.12 + (q * math.cos(an) + t * math.sin(an)) * 0.50 for an in [(0.15 + 0.7 * i / 8) * math.pi * (1 if t.z > 0 else -1) for i in range(9)]], 0.05, "hull", 8)

# ---- joints: what is taken out of a part so that the part moving in it never touches it: (a, b, ra, rb) are cones, a == b balls ---
CUT = {}
NP = Vector((7.35, 0, CZ - 0.28))
cyl(NP - Vector((0.85, 0, 0)), NP, 0.48, "steel", seg=64, r2=0.44, bevel=0.02)      # the cup the nose turns in
flange(NP - Vector((0.07, 0, 0)), (1, 0, 0), 0.37, 0.52, 0.05, 18, "brass", 0.018)
flange(NP - Vector((0.84, 0, 0)), (1, 0, 0), 0.40, 0.66, 0.05, 20, "dark", 0.024)
for k in range(10):
    a = math.pi * k / 5
    fbox(Fr(NP - Vector((0.79, 0, 0)), (0, math.cos(a), math.sin(a)), (1, 0, 0)), 0.43, 0.62, -0.016, 0.016, -0.02, 0.20, "steel", (1, 0.3), bevel=0.003)
CUT["body"] = [(NP, NP, 0.365, 0.365), (NP, NP + Vector((0.4, 0, 0)), 0.365, 0.62)]
# ---- snout: the star nose feels the earth ahead ---------------------------------------------------------------------
ball(NP, 0.345, "steel", sub=4)
cyl(NP + Vector((0.05, 0, 0)), NP + Vector((0.28, 0, 0)), 0.27, "dark", seg=40)
ring(NP + Vector((0.28, 0, 0)), (1, 0, 0), 0.28, 0.07, "brass")
flange(NP + Vector((0.33, 0, 0)), (1, 0, 0), 0.20, 0.30, 0.03, 16, "dark", 0.014)
ball(NP + Vector((0.16, 0, 0)), 0.26, "dark")
for s in (-1, 1):
    cyl(NP + Vector((0.28, s * 0.10, 0.02)), NP + Vector((0.45, s * 0.12, 0.02)), 0.075, "rubber", seg=14)
for k in range(22):
    a = 2 * math.pi * (k + 0.5) / 22
    ln = 0.62 + 0.16 * math.sin(a * 3 + 1) + random.uniform(-0.04, 0.05)
    d = Vector((0, math.cos(a), math.sin(a)))
    pts, rr = [], []
    for i in range(8):
        t = i / 7
        pts.append(NP + d * (0.30 + ln * math.sin(t * 1.25)) + Vector((0.27 + 0.55 * t ** 1.6, 0, 0)))
        rr.append(0.075 * (1 - 0.45 * t) + (0.012 if i % 2 else 0))
    tube(pts, rr, "red" if k % 3 else "brass", 8)
    cyl(pts[0] - (pts[1] - pts[0]).normalized() * 0.03, pts[0] + (pts[1] - pts[0]).normalized() * 0.10, 0.098, "dark", seg=6)
    cyl(pts[0] + (pts[1] - pts[0]).normalized() * 0.10, pts[0] + (pts[1] - pts[0]).normalized() * 0.15, 0.088, "steel", r2=0.078, seg=24)
    ball(pts[-1], 0.045, "cyan", sub=2)
for s in (-1, 1):   # whisker rods
    for k in range(5):
        p = surf(6.1 - k * 0.13, 0.25 + 0.17 * k if s > 0 else math.pi - 0.25 - 0.17 * k, 0.06)
        tube([p, p + Vector((0.25, s * 0.5, 0.06 + 0.07 * k)), p + Vector((0.3, s * 1.05, 0.02 + 0.2 * k))], [0.018, 0.012, 0.004], "steel", 6)
        foot(p, outward(p.x, 0.25 + 0.17 * k if s > 0 else math.pi - 0.25 - 0.17 * k), 0.055, 0.02, 6, "dark", 0.007)
        wd_ = Vector((0.25, s * 0.5, 0.06 + 0.07 * k)).normalized()
        cyl(p - wd_ * 0.04, p + wd_ * 0.10, 0.030, "brass", seg=6)
for s in (-1, 1):   # headlamps where the sunken eyes would be
    for k, (lx, la, r) in enumerate(((5.55, 0.62, 0.21), (5.05, 0.80, 0.15))):
        a = la if s > 0 else math.pi - la
        p, d = surf(lx, a, 0.06), Vector((0.92, s * 0.28, 0.22)).normalized()
        cyl(p - d * 0.2, p + d * 0.20, r * 0.8, "dark", r2=r * 1.1, seg=24)
        ring(p + d * 0.2, d, r * 1.1, 0.03, "brass")
        n_ = outward(lx, a)
        foot(p, n_, r * 1.5, 0.04, 8, "dark", 0.018)
        flange(p + d * 0.17, d, r * 1.02, r * 1.28, 0.03, 12, "steel", 0.012)
        sd_ = d.cross(n_).normalized()
        for e in (-1, 1):
            cyl(p + sd_ * e * r * 0.80 + d * 0.05, p + sd_ * e * r * 1.28 + d * 0.05, r * 0.24, "steel", seg=24)
            cyl(p + sd_ * e * r * 1.24 + d * 0.05, p + sd_ * e * r * 1.38 + d * 0.05, r * 0.20, "brass", seg=6)
            fbox(Fr(p + sd_ * e * r * 1.18, d, n_), -0.06, 0.10, -0.02, 0.02, -0.04, r * 0.9, "dark", bevel=0.004)
        bm_obj("l", lambda b: bmesh.ops.create_cone(b, cap_ends=True, segments=24, radius1=r, radius2=r, depth=0.02), "lamp", at(p + d * 0.19, d))
        for w in (-0.5, 0, 0.5):
            cyl(p + d * 0.22 + Vector((0, 0, -r)) + Vector((0, w * r, 0)), p + d * 0.22 + Vector((0, 0, r)) + Vector((0, w * r, 0)), 0.012, "dark", seg=6)


# ---- hands ----------------------------------------------------------------------------------------------------------
def piston(a, b, r):
    a, b = Vector(a), Vector(b)
    m = a.lerp(b, 0.55)
    cyl(a, m, r, "ochre", seg=16)
    cyl(m - (b - a).normalized() * 0.02, m + (b - a).normalized() * 0.07, r * 1.18, "dark", seg=16)
    cyl(m, b, r * 0.55, "chrome", seg=16)
    for p in (a, b):
        ball(p, r * 1.15, "steel", sub=2)
    tube([a + Vector((0, 0, r)), a.lerp(m, 0.5) + Vector((0, 0, r * 2.4)), m + Vector((0, 0, r * 1.2))], r * 0.2, "rubber", 6)


def claw(p, d, up, ln, r):
    pts, rr = [], []
    for i in range(12):
        t = i / 11
        pts.append(p + d * ln * t - up * ln * 0.34 * t ** 2.1)
        rr.append(r * (1 - t) ** 0.72 + 0.012)
    tube(pts, rr, "claw", 10, flat=0.62)
    tube([p - d * 0.10, p + d * 0.16], [r * 1.35, r * 1.18], "dark", 12)
    for k in (-0.06, 0.12):
        ring(p + d * k, d, r * 1.28, 0.025, "brass", seg=20)


def hand(sh, mir, size=1.0, swing=0.0):
    """The shovel of a mole: palm turned outward, five claws and the sickle bone (false thumb) that widens it."""
    sh = Vector(sh)
    s = -1 if mir else 1
    # shoulder drum: the upper arm turns about its own length here - that twist is the digging stroke
    ax = Vector((0.30, s * 0.94, 0.02)).normalized()
    c0, c1, RD = -0.12, 0.54, 0.90
    cyl(sh + ax * c0, sh + ax * c1, RD, "dark", seg=64, bevel=0.02)
    ring(sh + ax * (c1 - 0.01), ax, RD - 0.06, 0.055, "steel", seg=64)
    q = ax.orthogonal().normalized()
    t = ax.cross(q)
    for k in range(24):
        a = k * math.pi / 12
        bolt(sh + ax * c1 + (q * math.cos(a) + t * math.sin(a)) * 0.71, ax, 0.04)
    for k in range(44):   # ring gear
        a = k * math.pi / 22
        d = q * math.cos(a) + t * math.sin(a)
        bm_obj("tooth", lambda b: bmesh.ops.create_cube(b, size=1), "steel", at(sh + ax * 0.30 + d * (RD + 0.02), d, (0.07, 0.07, 0.12)))
    # the ball of the upper arm sits in the drum, centred on the point it all turns about
    S1 = sh + ax * 0.42
    # humerus: broad and flat like a plate
    ball(S1, 0.46, "steel", sub=4)
    el = sh + ax * 1.05 * size + Vector((0.25, 0, -0.1)) * size
    fw = Vector((math.cos(swing), 0, math.sin(swing)))
    up = fw.cross(ax).normalized() * (1 if fw.cross(ax).z > 0 else -1)
    wd = up.cross(ax).normalized()
    v, f = [], []
    for c, w, h in ((S1 + ax * 0.22, 0.20, 0.20), (S1 + ax * 0.46, 0.20, 0.20), (S1 + ax * 0.70, 0.40, 0.25), (el, 0.52, 0.30)):
        for k in range(12):
            a = 2 * math.pi * k / 12
            v.append(c + (wd * math.cos(a) * w + up * math.sin(a) * h) * size)
    for i in range(3):
        for k in range(12):
            f.append((i * 12 + k, i * 12 + (k + 1) % 12, (i + 1) * 12 + (k + 1) % 12, (i + 1) * 12 + k))
    f += [tuple(reversed(range(12))), tuple(range(36, 48))]
    obj("humerus", v, f, "ochre", bevel=0.03)
    ball(el, 0.40 * size, "steel")
    ring(el, wd, 0.42 * size, 0.07 * size, "brass")
    # palm
    pf = (Vector((0.88, s * 0.40, -0.10))).normalized()      # where the fingers point
    pn = (Vector((-0.36, s * 0.90, -0.12))).normalized()      # palm faces out and back
    pn = (pn - pf * pn.dot(pf)).normalized()
    rot = Matrix.Rotation(swing, 3, ax)
    pf, pn = rot @ pf, rot @ pn
    pw = pf.cross(pn).normalized()
    pc = el + pf * 0.75 * size + ax * 0.12 * size
    v, f = [], []
    NU, NV = 12, 16
    for side in (1, -1):
        for iu in range(NU + 1):
            for iv in range(NV + 1):
                u, w = iu / NU * 2 - 1, iv / NV * 2 - 1
                k = 1 - 0.18 * abs(u) ** 3
                wide = (0.98 - 0.14 * u * u) * w
                cup = 0.20 * (w * w + 0.5 * u * u)
                v.append(pc + (pf * u * 0.80 * k + pw * wide + pn * (cup - (0.16 * math.sqrt(max(0.02, 1 - 0.92 * max(abs(u), abs(w)) ** 4)) if side < 0 else 0.0))) * size)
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
    obj("palm", v, f, "hull", bevel=0.0)
    for w in (-0.66, -0.33, 0.0, 0.33, 0.66):   # tendons and knuckle plates on the back of the hand
        tube([pc + (pf * u * 0.75 + pw * w * 0.95 + pn * (-0.20 + 0.18 * (w * w + 0.5 * u * u))) * size for u in (-0.9, -0.4, 0.1, 0.6, 0.95)], [0.07 * size] * 4 + [0.10 * size], "steel", 8)
        for u in (-0.55, 0.0, 0.5):
            c = pc + (pf * u * 0.75 + pw * (w + 0.16) * 0.95 + pn * (-0.13 + 0.18 * (w * w + 0.5 * u * u))) * size
            if abs(w + 0.16) < 0.8:
                bolt(c - pn * 0.03, -pn, 0.04 * size)
    for k, w in enumerate((-0.80, -0.42, 0.0, 0.42, 0.80)):
        ln = (1.05, 1.32, 1.45, 1.35, 1.05)[k] * size
        d = (pf + pw * w * 0.42).normalized()
        claw(pc + (pf * 0.74 * (1 - 0.14 * w * w) + pw * w * 0.92 + pn * 0.10 * abs(w)) * size, d, -pn, ln, 0.19 * size)
    # os falciforme
    # the false thumb grows out of the heel of the palm, held along its length by two knuckles; its point is free
    Th_ = lambda t: pc + (pf * (-0.70 + 1.45 * t) + pw * (-0.70 - 0.56 * math.sin(min(1.0, t * 1.25) * math.pi / 2)) + pn * (0.06 + 0.10 * t)) * size
    tube([Th_(i / 15) for i in range(16)], [size * (0.20 * (1 - i / 15) ** 0.75 + 0.02) for i in range(16)], "claw", 14, flat=0.75)
    for t_, u_ in ((0.12, -0.52), (0.36, -0.16), (0.60, 0.20)):
        tube([pc + (pf * u_ - pw * 0.66 + pn * 0.04) * size, Th_(t_)], [0.15 * size, 0.11 * size], "dark", 12)
    # muscles
    root = sh + Vector((-1.5, 0, 0)) * size
    for k, (dx, an, u_) in enumerate(((0.0, 0.45, 0.66), (0.2, -0.60, -0.60))):
        x_, a_ = root.x + dx, an if s > 0 else math.pi - an
        e_ = el + up * u_ * size + ax * (-0.12 if k == 0 else 0.10)
        cyl(el + up * u_ * 0.15 * size, e_ - up * math.copysign(0.07, u_), 0.20, "dark", r2=0.15, seg=28)      # the seat of the rod's ball
        piston(surf(x_, a_, 0.68 if k == 0 else 0.72), e_, 0.17 * size if k == 0 else 0.15 * size)
    piston(el + up * 0.30 * size, pc - pf * 0.45 * size - pn * 0.28 * size + pw * 0.35 * size, 0.10 * size)
    piston(el - up * 0.22 * size, pc - pf * 0.45 * size - pn * 0.28 * size - pw * 0.35 * size, 0.10 * size)
    for k in range(4):
        a, b = S1 + ax * 0.56 + up * (0.12 - 0.08 * k) - wd * 0.12, el + Vector((0, 0, 0.34 - 0.12 * k)) * size
        tube([a, a.lerp(b, 0.35) - wd * 0.16 + up * 0.10, a.lerp(b, 0.75) - wd * 0.22 + up * 0.10, b], 0.035 * size, "rubber", 8)


JR = ((0.45, 2.07, 0.68), (-0.60, 2.27, 0.72))
for s in (1, -1):   # in the hull: a round housing the drum turns in, and a seat for the ball of each piston
    sh_, ax_ = Vector((3.75, s * 1.62, 2.0)), Vector((0.30, s * 0.94, 0.02)).normalized()
    cyl(sh_ - ax_ * 0.21, sh_ + ax_ * 0.38, 1.09, "steel", seg=72, bevel=0.02)
    for k in range(36):
        a = k * math.pi / 18
        q = ax_.orthogonal().normalized()
        bolt(sh_ + ax_ * 0.38 + (q * math.cos(a) + ax_.cross(q) * math.sin(a)) * 1.05, ax_, 0.022)
    CUT["body"] += [(sh_ - ax_ * 0.15, sh_ + ax_ * 1.0, 0.925, 0.925), (sh_ + ax_ * 0.20, sh_ + ax_ * 1.0, 1.01, 1.01)]
    for an, x_, of_ in JR:
        a_ = an if s > 0 else math.pi - an
        cyl(surf(x_, a_, -0.12), surf(x_, a_, of_ - 0.09), 0.34, "dark", r2=0.15, seg=32, bevel=0.01)
        ring(surf(x_, a_, of_ - 0.17), surf(x_, a_, 1) - surf(x_, a_, 0), 0.20, 0.03, "brass", seg=32)
hand((3.75, 1.62, 2.0), False, 1.12, 0.30)
hand((3.75, -1.62, 2.0), True, 1.12, 0.22)
# ---- rear wheels, on trailing arms: wheel turns on the arm, arm swings on the hull -----------------------------------------
try:
    flush("body")
except NameError:
    PIVOT, flush = {}, lambda part: None
WR, WA, WP = 0.68, Vector((-4.0, 0, 0.70)), Vector((-2.95, 0, 1.10))    # wheel radius, axle, arm's pivot


def lathe(name, c, s, prof, mat, seg=72):
    """Solid of revolution round a sideways axis through c: closed profile of (radius, y)."""
    v = [c + Vector((r * math.cos(2 * math.pi * k / seg), s * y, r * math.sin(2 * math.pi * k / seg))) for r, y in prof for k in range(seg)]
    n = len(prof)
    obj(name, v, [(i * seg + k, i * seg + (k + 1) % seg, ((i + 1) % n) * seg + (k + 1) % seg, ((i + 1) % n) * seg + k) for i in range(n) for k in range(seg)], mat)


for s, SD in ((1, "L"), (-1, "R")):
    Y = lambda p, y: Vector((p.x, s * y, p.z))
    cyl(Y(WP, 1.5), Y(WP, 2.13), 0.30, "dark", r2=0.22, seg=48, bevel=0.015)
    flange(Y(WP, 2.02), (0, s, 0), 0.12, 0.255, 0.05, 10, "brass", 0.018)
    foot(Y(WP, 1.76), (0, s, 0), 0.40, 0.05, 12, "dark", 0.028, 8, 0.26)
    SA_ = Vector((-2.05, s * 2.235, 0.86))
    foot(Vector((SA_.x, s * 1.72, SA_.z)), (0, s, 0), 0.24, 0.05, 8, "dark", 0.020, 6, 0.11)
    cyl(Vector((SA_.x, s * 1.45, SA_.z)), Vector((SA_.x, s * 2.15, SA_.z)), 0.12, "dark", r2=0.085, seg=32)
    G = Fr(SA_, (-1, 0, 0), (0, 0, 1))
    for e in (-1, 1):
        a_, b_ = sorted((e * 0.042, e * 0.070))
        link(G, (0, 0), 0.060, (-0.11, 0), 0.075, a_, b_, "dark")
    fbox(G, -0.20, -0.085, -0.070, 0.070, -0.085, 0.085, "dark")
    cyl(Vector((SA_.x + 0.14, s * 2.05, SA_.z)), Vector((SA_.x + 0.14, s * 2.235, SA_.z)), 0.075, "dark", seg=24)
    fbox(Fr(Vector((SA_.x, s * 2.07, SA_.z)), (1, 0, 0), (0, 0, 1)), -0.06, 0.20, -0.06, 0.06, -0.075, 0.075, "dark")
    pin(G, 0, 0, 0.030, 0.070)
    CUT["body"] += [(Y(WP, 1.76), Y(WP, 2.3), 0.115, 0.115)]
    flush("body")
    cyl(Y(WP, 1.80), Y(WP, 2.24), 0.10, "steel", seg=48)                 # pin in the hull
    cyl(Y(WP, 2.18), Y(WP, 2.30), 0.21, "ochre", seg=48, bevel=0.012)
    cyl(Y(WA, 2.18), Y(WA, 2.29), 0.16, "ochre", seg=48, bevel=0.012)
    d = (WA - WP).normalized()
    n = Vector((-d.z, 0, d.x))
    v = [Y(p, 0) + Vector((0, s * y, 0)) for p in (WP + n * 0.17, WP - n * 0.17, WP.lerp(WA, 0.5) - n * 0.10, WA - n * 0.12, WA + n * 0.12, WP.lerp(WA, 0.5) + n * 0.10) for y in (2.19, 2.28)]
    obj("arm", v, [tuple(range(0, 12, 2)), tuple(range(11, 0, -2))] + [(2 * k, 2 * k + 1, (2 * k + 3) % 12, (2 * k + 2) % 12) for k in range(6)], "ochre", smooth=False)
    cyl(Y(WA, 2.22), Y(WA, 2.60), 0.085, "steel", seg=48)               # axle
    flange(Y(WA, 2.27), (0, s, 0), 0.09, 0.155, 0.02, 0, "steel")
    cyl(Y(WP, 2.295), Y(WP, 2.315), 0.12, "steel", seg=48, bevel=0.004)
    cyl(Y(WP, 2.31), Y(WP, 2.335), 0.07, "brass", seg=6)
    SB_ = Vector((-2.92, 0, 0.80))
    G = Fr(Y(SB_, 2.235), (-1, 0, 0), (0, 0, 1))
    for e in (-1, 1):
        a_, b_ = sorted((e * 0.042, e * 0.070))
        link(G, (0, 0), 0.060, (0.03, 0.22), 0.11, a_, b_, "ochre")
    pin(G, 0, 0, 0.030, 0.070)
    for k in range(8):
        q = Vector((math.cos(k * math.pi / 4), 0, math.sin(k * math.pi / 4)))
        bolt(Y(WP, 2.30) + q * 0.15, (0, s, 0), 0.022)
    PIVOT["swing" + SD] = tuple(Y(WP, 2.24))
    flush("swing" + SD)
    c = Y(WA, 0)
    lathe("rim", c, s, [(0.46, 2.36), (0.54, 2.34), (0.54, 2.74), (0.46, 2.72), (0.44, 2.62), (0.44, 2.46)], "steel")
    lathe("tyre", c, s, [(0.50, 2.35), (0.57, 2.33), (0.62, 2.36), (0.64, 2.44), (0.645, 2.54), (0.64, 2.64), (0.62, 2.72), (0.57, 2.75), (0.50, 2.73)], "rubber")
    lathe("rimline", c, s, [(0.45, 2.71), (0.49, 2.71), (0.49, 2.745), (0.45, 2.745)], "brass")
    cyl(Y(WA, 2.33), Y(WA, 2.72), 0.17, "dark", seg=48, bevel=0.01)
    cyl(Y(WA, 2.70), Y(WA, 2.78), 0.10, "brass", seg=32, bevel=0.01)
    for k in range(10):   # spokes, a little twisted round the hub
        a = 2 * math.pi * k / 10
        p, q = Vector((math.cos(a), 0, math.sin(a))), Vector((math.cos(a + 0.22), 0, math.sin(a + 0.22)))
        cyl(Y(WA, 2.52) + p * 0.13, Y(WA, 2.54) + q * 0.47, 0.048, "ochre", r2=0.036, seg=16)
        a_, b_ = Y(WA, 2.52) + p * 0.13, Y(WA, 2.54) + q * 0.47
        d_ = (b_ - a_).normalized()
        cyl(a_ + d_ * 0.02, a_ + d_ * 0.075, 0.062, "dark", seg=6)
        cyl(b_ - d_ * 0.085, b_ - d_ * 0.03, 0.054, "dark", seg=6)
        fbox(Fr(b_ - d_ * 0.02, d_, (0, 1, 0)), -0.016, 0.03, -0.085, 0.085, -0.075, 0.075, "steel", bevel=0.004)
        for e1 in (-1, 1):
            bolt(b_ - d_ * 0.038 + Vector((0, e1 * 0.055, 0)), -d_, 0.013)
        bolt(Y(WA, 2.72) + p * 0.135, (0, s, 0), 0.018)
    for k in range(40):   # cleats, in two leaning rows
        a = 2 * math.pi * k / 40
        o_, y_ = Vector((math.cos(a), 0, math.sin(a))), 2.44 if k % 2 else 2.64
        t_ = Vector((-math.sin(a), 0, math.cos(a)))
        w_ = (Vector((0, s, 0)) + t_ * (0.35 if k % 2 else -0.35)).normalized()
        u_ = o_.cross(w_).normalized()
        vv = [Y(WA, y_) + o_ * r_ + w_ * a_ * 0.11 + u_ * b_ * (0.026 if r_ < 0.65 else 0.018) for r_ in (0.60, 0.68) for a_, b_ in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        fbox(Fr(Y(WA, y_) + o_ * 0.632, u_, o_), -0.058, 0.058, -0.112, 0.112, -0.02, 0.016, "dark", bevel=0.003)
        for e1 in (-1, 1):
            for e2 in (-1, 1):
                bolt(Y(WA, y_) + o_ * 0.649 + u_ * e1 * 0.042 + w_ * e2 * 0.075, o_, 0.010)
        obj("cleat", vv, [(3, 2, 1, 0), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], "steel", smooth=False)
    PIVOT["roll" + SD] = tuple(Y(WA, 2.54))
    CUT["roll" + SD] = [(Y(WA, 2.2), Y(WA, 2.64), 0.10, 0.10)]
    flush("roll" + SD)

def shock_len(deg):
    R_ = Matrix.Rotation(math.radians(deg), 3, "Y")
    b_ = Vector((-2.92, 0, 0.80)) - WP
    return (WP + R_ @ b_ - Vector((-2.05, 0, 0.86))).length


sl_ = [shock_len(d_) for d_ in range(-21, 22)]
ram("shock", min(sl_), max(sl_), 0.052, 0.030, 0.036)
EXTRA_INL.append("const FVector ShockA(-2.05, 2.235, 0.86), ShockB(-2.92, 2.235, 0.80);")
# ---- tail and back --------------------------------------------------------------------------------------------------

def top(x, y=0.0):
    a = math.pi / 2 - y / max(0.5, rad(x))
    return surf(x, a, 0.14)


for s in (1, -1):   # spine pipes
    for k, (y, r, m) in enumerate(((0.62, 0.085, "brass"), (0.86, 0.06, "steel"), (1.04, 0.045, "rubber"))):
        lp_ = [top(3.6 - 0.5 * i, s * y) + Vector((0, 0, 0.06 + 0.02 * math.sin(i * 1.3 + k))) for i in range(13)]
        for e_, q_ in ((0, 0.5), (-1, -0.5)):      # both ends turn down into a bolted flange on the hull
            pe_ = lp_[e_] + Vector((q_ * 0.22, 0, 0))
            lp_ = [pe_ + Vector((q_ * 0.07, 0, -0.16)), pe_ + Vector((q_ * 0.06, 0, -0.04)), pe_] + lp_ if e_ == 0 else lp_ + [pe_, pe_ + Vector((q_ * 0.06, 0, -0.04)), pe_ + Vector((q_ * 0.07, 0, -0.16))]
            foot(pe_ + Vector((q_ * 0.065, 0, -0.09)), Vector((0, 0, 1)), r * 2.3, 0.02, 8, "dark", 0.014)
            cyl(pe_ + Vector((q_ * 0.063, 0, -0.07)), pe_ + Vector((q_ * 0.061, 0, -0.045)), r * 1.5, "brass", seg=6)
        tube(lp_, r, m, 12)
        for i in range(1, 12, 2):
            p = top(3.6 - 0.5 * i, s * y) + Vector((0, 0, 0.06))
            ring(p, (1, 0, 0), r * 1.2, 0.025, "dark", seg=16)
            b_ = top(3.6 - 0.5 * i, s * y)
            fbox(Fr(b_ - Vector((0, 0, 0.10)), (0, s, 0), (0, 0, 1)), -r * 2.3, r * 2.3, -0.04, 0.04, -0.03, 0.05, "dark", bevel=0.004)
            fbox(Fr(b_ - Vector((0, 0, 0.10)), (0, s, 0), (0, 0, 1)), -r * 0.7, r * 0.7, -0.026, 0.026, 0.0, 0.12 + 0.02 * math.sin(i * 1.3 + k), "dark", bevel=0.004)
            for e in (-1, 1):
                bolt(b_ + Vector((0, e * r * 1.75, -0.046)), (0, 0, 1), 0.018)
for s in (1, -1):   # exhausts
    p = top(-3.1, s * 0.55)
    tube([p, p + Vector((-0.1, s * 0.05, 0.55)), p + Vector((-0.35, s * 0.12, 1.0)), p + Vector((-0.85, s * 0.16, 1.28))], [0.17, 0.16, 0.16, 0.18], "dark", 16)
    ring(p + Vector((-0.85, s * 0.16, 1.28)), (-1, 0, 0.5), 0.17, 0.03, "steel")
    foot(p - Vector((0, 0, 0.06)), Vector((-0.1, s * 0.12, 1)), 0.36, 0.06, 10, "dark", 0.030, 8, 0.17)
    for q_, h_, d__ in ((p + Vector((-0.10, s * 0.05, 0.55)), 0.0, Vector((-0.35, s * 0.09, 1))), (p + Vector((-0.35, s * 0.12, 1.0)), 0.0, Vector((-0.75, s * 0.07, 0.65)))):
        d__ = d__.normalized()
        for e in (-1, 1):
            flange(q_ if e > 0 else q_, d__ * e, 0.10, 0.235, 0.028, 10, "dark", 0.016)
    for k in range(3):
        ring(p + Vector((-0.05 * k, s * 0.02 * k, 0.2 + 0.16 * k)), (0, 0, 1), 0.19, 0.03, "brass", seg=20)
for k in range(16):   # hoses and cables slung along the flanks
    s = random.choice((1, -1))
    x0 = random.uniform(-4.5, 2.0)
    a0 = random.uniform(-0.5, 0.75)
    pp = []
    for i in range(7):
        a = a0 + 0.12 * math.sin(i * 1.1 + k)
        pp.append(surf(x0 + 0.28 * i, a if s > 0 else math.pi - a, 0.16 + 0.07 * math.sin(i / 6 * math.pi)))
    rh_ = random.choice((0.02, 0.03, 0.045))
    tube(pp, rh_, random.choice(("rubber", "brass", "rubber", "red")), 8)
    for i in (0, 3, 6):
        a = a0 + 0.12 * math.sin(i * 1.1 + k)
        n_ = outward(x0 + 0.28 * i, a if s > 0 else math.pi - a)
        t_ = (pp[min(6, i + 1)] - pp[max(0, i - 1)]).normalized()
        if i in (0, 6):      # an elbow union on a bolted base
            cyl(pp[i] - n_ * 0.16, pp[i] + n_ * rh_ * 1.5, rh_ * 1.5, "dark", seg=6)
            cyl(pp[i] - t_ * rh_ * 2.2, pp[i] + t_ * rh_ * 2.2, rh_ * 1.45, "brass", seg=6)
            foot(pp[i] - n_ * 0.10, n_, rh_ * 3.2, 0.015, 6, "dark", rh_ * 0.4)
        else:                # a clip
            cyl(pp[i] - t_ * 0.03, pp[i] + t_ * 0.03, rh_ * 1.5, "steel", seg=20)
            fbox(Fr(pp[i], t_, n_), -0.03, 0.03, -rh_ * 3, rh_ * 3, -0.30, -0.10, "steel", bevel=0.003)
            fbox(Fr(pp[i], t_, n_), -0.018, 0.018, -rh_ * 0.8, rh_ * 0.8, -0.12, 0.0, "steel", bevel=0.002)
            for e in (-1, 1):
                bolt(pp[i] - n_ * 0.098 + n_.cross(t_) * e * rh_ * 2.3, n_, rh_ * 0.42)
# ---- stern: the hull closes to a round collar; the six petals of the tail are hinged on its rim ------------------------------------
TC, TR, TX = 2.42, 1.36, -6.13     # axis height, radius of the petals' skin at the root, where they begin
v, f = [], []
rows = [(-5.80, None, 0.05), (-5.95, None, 0.07), (-6.04, 1.49, 0), (-6.10, 1.40, 0), (-6.11, 1.36, 0), (-6.11, 1.27, 0), (-6.06, 1.255, 0), (-5.98, 1.25, 0), (-5.90, 1.30, 0), (-5.80, None, -0.115)]
for x_, r_, off_ in rows:
    for k in range(96):
        a = 2 * math.pi * k / 96
        v.append(surf(x_, a, off_) if r_ is None else Vector((x_, r_ * math.cos(a), TC + r_ * math.sin(a))))
nr = len(rows)
for i in range(nr):
    for k in range(96):
        f.append((i * 96 + k, i * 96 + (k + 1) % 96, ((i + 1) % nr) * 96 + (k + 1) % 96, ((i + 1) % nr) * 96 + k))
obj("collar", v, f, "steel")
for k in range(30):
    a = 2 * math.pi * (k + 0.5) / 30
    bolt((-6.065, 1.455 * math.cos(a), TC + 1.455 * math.sin(a)), (-0.7, 0.7 * math.cos(a), 0.7 * math.sin(a)), 0.026)
HX, HR = TX - 0.02, TR + 0.09      # the petals' hinges: how far aft, how far out
ring((TX + 0.030, 0, TC), (1, 0, 0), 1.318, 0.013, "rubber", seg=120)
for k in range(6):
    a = math.pi / 2 - k * math.pi / 3
    e_ = Vector((0, math.cos(a), math.sin(a)))
    F = Fr(Vector((HX, 0, TC)) + e_ * HR, (-1, 0, 0), e_)
    cn_ = (Vector((-0.87, 0, 0)) + e_ * 0.50).normalized()
    for y_ in (-0.50, -0.18, 0.18, 0.50):
        link(F, (0, 0), 0.060, (-0.17, 0.02), 0.075, y_ - 0.022, y_ + 0.022, "dark", bevel=0.004)
        fcyl(F, (0, y_ - 0.026, 0), (0, y_ + 0.026, 0), 0.047, "steel")
        rr_ = math.sqrt(max(0.1, 1.565 ** 2 - y_ ** 2))
        pc_ = Vector((-5.995, 0, TC)) + e_ * rr_ + F.y * y_
        rad_ = (Vector((0, pc_.y, pc_.z - TC))).normalized()
        G = Fr(pc_, (Vector((-0.50, 0, 0)) - rad_ * 0.87), Vector((-0.87, 0, 0)) + rad_ * 0.50)
        fbox(G, -0.075, 0.065, -0.095, 0.095, -0.05, 0.030, "dark", bevel=0.005)
        for u_ in (-0.045, 0.040):
            for w_ in (-0.068, 0.068):
                bolt(G(u_, w_, 0.033), G.z, 0.014)
    fcyl(F, (0, -0.555, 0), (0, 0.555, 0), 0.031, "steel")
    for e in (-1, 1):      # a rotary motor on either end of the pin
        fcyl(F, (0, e * 0.520, 0), (0, e * 0.640, 0), 0.070, "ochre", bevel=0.005)
        fcyl(F, (0, e * 0.518, 0), (0, e * 0.540, 0), 0.084, "dark")
        fcyl(F, (0, e * 0.625, 0), (0, e * 0.660, 0), 0.050, "dark", seg=6)
        for q_ in range(6):
            bolt(F(0.072 * math.cos(q_ * 1.0472), e * 0.542, 0.072 * math.sin(q_ * 1.0472)), F.y * e, 0.009)
        fcyl(F, (0.0, e * 0.58, 0.05), (0.0, e * 0.58, 0.115), 0.018, "brass", seg=6)
        tube([F(0, e * 0.58, 0.10), F(-0.03, e * 0.58, 0.135), F(-0.14, e * 0.565, 0.15), F(-0.20, e * 0.55, 0.06)], 0.011, "steel", 10)
v, f, na_ = [], [], 24      # the apron the lower petal's root swings under
for x_ in (-6.04, -6.205):
    for r_ in (1.196, 1.214):
        for q_ in range(na_ + 1):
            a = -math.pi / 2 + math.radians(24) * (2 * q_ / na_ - 1)
            v.append(Vector((x_, r_ * math.cos(a), TC + r_ * math.sin(a))))
n_ = na_ + 1
for q_ in range(na_):
    f += [(q_, q_ + 1, n_ + q_ + 1, n_ + q_), (2 * n_ + q_, 3 * n_ + q_, 3 * n_ + q_ + 1, 2 * n_ + q_ + 1), (q_, 2 * n_ + q_, 2 * n_ + q_ + 1, q_ + 1), (n_ + q_, n_ + q_ + 1, 3 * n_ + q_ + 1, 3 * n_ + q_)]
f += [(0, n_, 3 * n_, 2 * n_), (na_, 2 * n_ + na_, 3 * n_ + na_, n_ + na_)]
obj("apron", v, f, "steel")
for q_ in range(7):
    a = -math.pi / 2 + math.radians(21) * (q_ / 3 - 1)
    cyl(Vector((-6.075, 1.19 * math.cos(a), TC + 1.19 * math.sin(a))), Vector((-6.075, 1.262 * math.cos(a), TC + 1.262 * math.sin(a))), 0.016, "dark", seg=6)
v = []   # threshold: from the cabin floor down to the lower petal
for x_, z_, t_ in ((-5.985, 1.385, 0.12), (-6.10, 1.30, 0.28)):
    for y_ in (-0.50, 0.50):
        v += [Vector((x_, y_, z_)), Vector((x_, y_, z_ - t_))]
obj("threshold", v, [(0, 2, 6, 4), (1, 5, 7, 3), (0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6)], "dark", smooth=False)
for s in (1, -1):   # lamps on the hull's shoulder, shining aft over the opening
    p = surf(-5.62, math.pi / 2 - s * 0.62, 0.06)
    cyl(p, p + Vector((-0.02, s * 0.03, 0.17)), 0.035, "dark", seg=16)
    foot(p, outward(-5.62, math.pi / 2 - s * 0.62), 0.10, 0.03, 6, "dark", 0.012)
    q = p + Vector((0.02, s * 0.03, 0.19))
    cyl(q, q + Vector((-0.17, 0, -0.03)), 0.065, "dark", r2=0.085, seg=24)
    bm_obj("l", lambda b: bmesh.ops.create_cone(b, cap_ends=True, segments=24, radius1=0.074, radius2=0.074, depth=0.02), "warm", at(q + Vector((-0.175, 0, -0.03)), (-1, 0, -0.25)))
p = surf(-5.35, -0.35, 0.0)   # the box the outside wheel is on
n_ = Vector((0, math.cos(-0.35), math.sin(-0.35)))
cyl(p - n_ * 0.12, p + n_ * 0.13, 0.11, "dark", seg=28, bevel=0.01)
ring(p + n_ * 0.12, n_, 0.10, 0.018, "steel")
foot(p + n_ * 0.07, n_, 0.22, 0.03, 10, "dark", 0.016, 5, 0.11)
flush_stern = True
bm = bmesh.new()
for p, d, r in BOLTS:
    bmesh.ops.create_icosphere(bm, subdivisions=1, radius=r, matrix=at(p, d, (1, 1, 0.65)))
me = bpy.data.meshes.new("bolts")
bm.to_mesh(me)
bm.free()
bo = bpy.data.objects.new("bolts", me)
S.collection.objects.link(bo)
bo.parent = SHIP
me.materials.append(M["steel"])
for p in me.polygons:
    p.use_smooth = True
dg = bpy.context.evaluated_depsgraph_get()
print("TRIS", sum(len(o.evaluated_get(dg).to_mesh().loop_triangles) if o.type == "MESH" else 0 for o in S.objects), "OBJECTS", len(S.objects), "BOLTS", len(BOLTS))

# ---- the world around it ----------------------------------------------------------------------------------------------
def earth(name, a, b, scale, rough=0.97):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    n, l = m.node_tree.nodes, m.node_tree.links
    bs = n["Principled BSDF"]
    tc = n.new("ShaderNodeTexCoord")
    t = n.new("ShaderNodeTexNoise")
    t.inputs["Scale"].default_value, t.inputs["Detail"].default_value, t.inputs["Roughness"].default_value = scale, 14, 0.7
    l.new(tc.outputs["Object"], t.inputs["Vector"])
    r = n.new("ShaderNodeValToRGB")
    r.color_ramp.elements[0].position, r.color_ramp.elements[0].color = 0.32, a + (1,)
    r.color_ramp.elements[1].position, r.color_ramp.elements[1].color = 0.68, b + (1,)
    l.new(t.outputs["Fac"], r.inputs["Fac"])
    l.new(r.outputs["Color"], bs.inputs["Base Color"])
    bs.inputs["Roughness"].default_value = rough
    bu = n.new("ShaderNodeBump")
    bu.inputs["Strength"].default_value, bu.inputs["Distance"].default_value = 0.9, 0.08
    t2 = n.new("ShaderNodeTexNoise")
    t2.inputs["Scale"].default_value, t2.inputs["Detail"].default_value = scale * 7, 10
    l.new(tc.outputs["Object"], t2.inputs["Vector"])
    l.new(t2.outputs["Fac"], bu.inputs["Height"])
    l.new(bu.outputs["Normal"], bs.inputs["Normal"])
    return m


M["conc"] = earth("conc", (0.05, 0.045, 0.04), (0.17, 0.14, 0.11), 0.8)
M["sand"], M["soil"], M["clod"] = earth("sand", (0.17, 0.095, 0.05), (0.36, 0.23, 0.13), 0.5), earth("soil", (0.04, 0.02, 0.011), (0.13, 0.068, 0.034), 0.9), earth("clod", (0.07, 0.035, 0.018), (0.2, 0.11, 0.06), 3)
ENV = bpy.data.objects.new("env", None)
S.collection.objects.link(ENV)


def ground(fn, size=70, n=260, mat="sand"):
    v, f = [], []
    for i in range(n + 1):
        for k in range(n + 1):
            x, y = (i / n * 2 - 1), (k / n * 2 - 1)
            x, y = math.copysign(abs(x) ** 1.8, x) * size, math.copysign(abs(y) ** 1.8, y) * size
            v.append((x, y, fn(x, y)))
    for i in range(n):
        for k in range(n):
            f.append((i * (n + 1) + k, (i + 1) * (n + 1) + k, (i + 1) * (n + 1) + k + 1, i * (n + 1) + k + 1))
    return obj("ground", v, f, mat, ENV)


def nz(x, y, s):
    return noise.fractal(Vector((x * s, y * s, 3.1)), 1.0, 2.0, 6)


def clods(n, where, lo=0.04, hi=0.5):
    bm = bmesh.new()
    for _ in range(n):
        p = where()
        if p is None:
            continue
        r = lo + (hi - lo) * random.random() ** 4
        ret = bmesh.ops.create_icosphere(bm, subdivisions=2, radius=r, matrix=Matrix.Translation(p) @ Euler([random.uniform(0, 6) for _ in range(3)]).to_matrix().to_4x4() @ Matrix.Diagonal((1, random.uniform(0.6, 1), random.uniform(0.5, 0.9))).to_4x4())
        sd = Vector([random.uniform(0, 50) for _ in range(3)])
        for q in ret["verts"]:
            q.co += (q.co - p).normalized() * r * 0.35 * noise.noise(q.co * (0.9 / r) + sd)
    me = bpy.data.meshes.new("clods")
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new("clods", me)
    S.collection.objects.link(o)
    o.parent = ENV
    me.materials.append(M["clod"])


def ruins():
    for _ in range(46):
        a, r = random.uniform(0, 6.28), random.uniform(30, 64)
        w, d, hh = random.uniform(2, 6), random.uniform(2, 6), random.uniform(2, 15) * random.random() + 2
        box((r * math.cos(a), r * math.sin(a), hh / 2 - 0.5), (w, d, hh), "conc", (random.uniform(-0.12, 0.12), random.uniform(-0.12, 0.12), a), 0.05, ENV)
        for _ in range(3):
            cyl((r * math.cos(a) + random.uniform(-3, 3), r * math.sin(a) + random.uniform(-3, 3), 0), (r * math.cos(a) + random.uniform(-4, 4), r * math.sin(a) + random.uniform(-4, 4), random.uniform(3, 12)), 0.07, "dark", seg=8, parent=ENV)


def light(kind, loc, rot, e, c, size=1.0):
    d = bpy.data.lights.new("l", kind)
    d.energy, d.color = e, c
    if kind == "SUN":
        d.angle = math.radians(size)
    elif kind == "SPOT":
        d.spot_size, d.spot_blend, d.shadow_soft_size = math.radians(58), 0.6, 0.15
    else:
        d.shadow_soft_size = size
    o = bpy.data.objects.new("l", d)
    S.collection.objects.link(o)
    o.location = loc
    o.rotation_euler = rot
    o.parent = ENV
    return o


def sky(top_c, hor_c, strength):
    w = bpy.data.worlds.new("w")
    S.world = w
    w.use_nodes = True
    n, l = w.node_tree.nodes, w.node_tree.links
    tc, sp, r = n.new("ShaderNodeTexCoord"), n.new("ShaderNodeSeparateXYZ"), n.new("ShaderNodeValToRGB")
    l.new(tc.outputs["Generated"], sp.inputs[0])
    l.new(sp.outputs["Z"], r.inputs["Fac"])
    r.color_ramp.elements[0].position, r.color_ramp.elements[0].color = 0.0, hor_c + (1,)
    r.color_ramp.elements[1].position, r.color_ramp.elements[1].color = 0.45, top_c + (1,)
    l.new(r.outputs["Color"], n["Background"].inputs["Color"])
    n["Background"].inputs["Strength"].default_value = strength


def haze(density, col, size=160, z=0):
    m = bpy.data.materials.new("haze")
    m.use_nodes = True
    n, l = m.node_tree.nodes, m.node_tree.links
    n.remove(n["Principled BSDF"])
    v = n.new("ShaderNodeVolumePrincipled")
    v.inputs["Density"].default_value, v.inputs["Color"].default_value = density, col + (1,)
    l.new(v.outputs["Volume"], n["Material Output"].inputs["Volume"])
    M["haze"] = m
    o = box((0, 0, z), (size, size, 60), "haze", (0, 0, 0), 0, ENV)
    return o


def shoot(name, cam, tgt, lens, ortho=None):
    d = bpy.data.cameras.new("c")
    d.lens = lens
    if ortho:
        d.type, d.ortho_scale = "ORTHO", ortho
    o = bpy.data.objects.new("c", d)
    S.collection.objects.link(o)
    o.location = cam
    o.rotation_euler = (Vector(tgt) - Vector(cam)).to_track_quat("-Z", "Y").to_euler()
    S.camera = o
    S.render.filepath = os.path.join(OUT, name + ".png")
    bpy.ops.render.render(write_still=True)
    print("SHOT", name)


S.render.engine = "CYCLES"
S.cycles.device = "CPU"
S.cycles.samples = int(os.environ.get("SAMPLES", "48"))
S.cycles.use_denoising = True
S.cycles.max_bounces, S.cycles.volume_bounces = 5, 0
S.render.threads_mode, S.render.threads = "FIXED", max(4, (os.cpu_count() or 8) - 6)
S.render.resolution_x, S.render.resolution_y = 1600, 900
S.view_settings.view_transform = "AgX"
S.view_settings.look = "AgX - Medium High Contrast"


def clear_env():
    for o in list(ENV.children):
        bpy.data.objects.remove(o, do_unlink=True)


if "hero" in SHOTS or "hand" in SHOTS:
    SHIP.location, SHIP.rotation_euler = (0, 0, -0.12), (0, 0, 0)
    gf = lambda x, y: 0.5 * nz(x, y, 0.05) + 0.10 * nz(x, y, 0.5) + max(0, (math.hypot(x, y) - 24) * 0.05) * (0.6 + nz(x, y, 0.06))
    ground(gf)
    clods(900, lambda: (lambda x, y: Vector((x, y, gf(x, y))))(random.gauss(0, 10), random.gauss(0, 10)), 0.03, 0.42)
    ruins()
    light("SUN", (0, 0, 10), (math.radians(62), 0, math.radians(128)), 5.0, (1.0, 0.72, 0.45), 1.5)
    sky((0.16, 0.17, 0.18), (0.55, 0.34, 0.18), 0.55)
    haze(0.0035, (0.9, 0.62, 0.4))
    if "hero" in SHOTS:
        shoot("hero", (9.5, 19.5, 4.2), (0.9, 0.2, 2.0), 40)
    if "hand" in SHOTS:
        shoot("hand", (8.6, 9.6, 3.1), (4.6, 2.2, 1.9), 44)
    clear_env()
if "dive" in SHOTS:
    SHIP.location, SHIP.rotation_euler = (0.6, 0, -1.75), (0, math.radians(25), 0)

    def gd(x, y):
        g = 0.4 * nz(x, y, 0.05) + 0.10 * nz(x, y, 0.5)
        r = math.hypot((x - 3.4) / 1.25, y)
        heave = 2.5 * math.exp(-((r - 3.7) / 1.25) ** 2) * (0.75 + 0.8 * nz(x, y, 0.45)) * (1.0 if x > -1.5 else math.exp(-((x + 1.5) / 2.2) ** 2))
        return g + heave + 0.22 * heave * nz(x, y, 1.9) - 0.7 * math.exp(-(r / 2.8) ** 2)
    ground(gd, n=420)

    def cl():
        a, r = random.uniform(0, 6.28), random.gauss(4.2, 1.3)
        x, y = 3.4 + r * 1.25 * math.cos(a), r * math.sin(a)
        return Vector((x, y, gd(x, y))) if x > -2.5 else None
    clods(3800, cl, 0.02, 0.42)

    def fl():
        s = random.choice((1, -1))
        t = random.random()
        return Vector((4.6 - 4.5 * t + random.gauss(0, 0.5), s * (2.4 + 3.4 * t + random.gauss(0, 0.5)), 0.8 + 4.6 * t * (1.25 - t) + random.gauss(0, 0.4)))
    clods(2600, fl, 0.012, 0.15)
    ruins()
    light("SUN", (0, 0, 10), (math.radians(60), 0, math.radians(-62)), 5.5, (1.0, 0.7, 0.42), 1.5)
    sky((0.16, 0.17, 0.18), (0.55, 0.34, 0.18), 0.5)
    haze(0.005, (0.9, 0.6, 0.38))
    # the chase camera of a third-person game
    shoot("dive", (-16.5, -13.0, 8.0), (2.6, 0.6, 0.9), 40)
    clear_env()
if "soil" in SHOTS:
    # Submerged: earth pressed all round, opened only by the lamps and by what the star nose feels.
    SHIP.location, SHIP.rotation_euler = (0, 0, 0), (0, math.radians(13), 0)

    def wall(x, y):
        r = math.hypot(x / 2.6, y * (0.28 if y < 0 else 1.0))
        return -1.0 + 0.085 * r ** 2.15 + 0.55 * nz(x, y, 0.35) + 0.2 * nz(x, y, 1.6)
    ground(wall, 34, 320, "soil")
    o = ground(lambda x, y: 8.6 - 0.085 * math.hypot(x / 2.6, y * (0.22 if y < 0 else 1.0)) ** 2.1 + 0.7 * nz(x + 40, y, 0.33) + 0.25 * nz(x, y + 9, 1.4), 34, 320, "soil")
    clods(700, lambda: (lambda x, y: Vector((x, y, wall(x, y))))(random.gauss(2, 7), random.gauss(0, 4)), 0.04, 0.7)
    clods(900, lambda: Vector((random.uniform(-7, 8), (1 if random.random() < 0.75 else -1) * random.gauss(3.6, 0.7), random.uniform(0.2, 6))), 0.012, 0.13)
    for k in range(46):   # roots and buried iron
        p = Vector((random.uniform(-10, 16), random.uniform(-8, 8), 7.4))
        pp = [p]
        for _ in range(9):
            pp.append(pp[-1] + Vector((random.gauss(0, 0.35), random.gauss(0, 0.35), -random.uniform(0.1, 0.5))))
        tube(pp, [0.09 * (1 - i / 11) for i in range(10)], "wood", 7, ENV)
    for s, e in ((0.75, 3800), (-0.75, 3800)):
        light("SPOT", (6.0, s * 1.1, 2.4), (math.radians(80), 0, math.radians(-90 - s * 10)), e, (1.0, 0.8, 0.52))
    light("POINT", (9.0, 0, 1.2), (0, 0, 0), 700, (0.15, 0.95, 0.85), 0.5)
    light("POINT", (-6, -7, 6.0), (0, 0, 0), 420, (1.0, 0.62, 0.34), 1.5)
    light("POINT", (-1, 5.5, 5.2), (0, 0, 0), 160, (1.0, 0.55, 0.28), 1.0)
    sky((0.004, 0.003, 0.002), (0.004, 0.003, 0.002), 1.0)
    haze(0.016, (0.75, 0.48, 0.3))
    # points where the nose has felt something hollow
    bm = bmesh.new()
    for k in range(900):
        a, b = random.uniform(0, 6.28), math.acos(random.uniform(-1, 1))
        p = Vector((19 + 4.5 * math.sin(b) * math.cos(a), 3 + 5.5 * math.sin(b) * math.sin(a), 2 + 2.6 * math.cos(b)))
        bmesh.ops.create_icosphere(bm, subdivisions=1, radius=0.028, matrix=Matrix.Translation(p))
    me = bpy.data.meshes.new("felt")
    bm.to_mesh(me)
    bm.free()
    fo = bpy.data.objects.new("felt", me)
    S.collection.objects.link(fo)
    fo.parent = ENV
    me.materials.append(M["cyan"])
    shoot("soil", (-10.5, -13.5, 4.6), (2.2, 0.4, 2.0), 30)
    clear_env()
if "sheet" in SHOTS:
    SHIP.location, SHIP.rotation_euler = (0, 0, 0), (0, 0, 0)
    light("SUN", (0, 0, 10), (math.radians(40), 0, math.radians(30)), 3.0, (1, 0.95, 0.88), 8)
    sky((0.5, 0.48, 0.45), (0.5, 0.48, 0.45), 0.6)
    S.render.resolution_x, S.render.resolution_y = 1600, 800
    shoot("side", (0, -40, 2.4), (-0.6, 0, 2.4), 50, 19)
    shoot("top", (-0.6, 0, 40), (-0.6, 0.001, 0), 50, 19)
    shoot("front", (40, 0, 2.2), (0, 0, 2.2), 50, 13)
if "save" in SHOTS:
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "earthship.blend"))
