# What stands on the globe and round it: marks for the cities (open, cliff, deep) and the ship, in iron and brass like the ship itself; the two moons; a ball.
# Run: blender -b --factory-startup -P Tools/mars_things.py
import bpy, bmesh, math, os
from mathutils import Vector, noise
OUT = "D:/GameDev/UE5Game/Art/Mars/mesh"
os.makedirs(OUT, exist_ok=True)
MAT = {n: bpy.data.materials.new(n) for n in ("brass", "iron", "lamp", "bone", "moon", "ball")}


def clear():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)


def add(bm_fn, mat, smooth=True):
    bm = bmesh.new(); bm_fn(bm)
    m = bpy.data.meshes.new("m"); bm.to_mesh(m); bm.free()
    m.materials.append(MAT[mat])
    for p in m.polygons:
        p.use_smooth = smooth
    o = bpy.data.objects.new("o", m); bpy.context.scene.collection.objects.link(o)
    return o


def lathe(prof, mat, seg=64):
    def f(bm):
        rows = [[bm.verts.new((r * math.cos(2 * math.pi * k / seg), r * math.sin(2 * math.pi * k / seg), z)) for k in range(seg)] for r, z in prof]
        for a, b in zip(rows, rows[1:]):
            for k in range(seg):
                bm.faces.new((a[k], a[(k + 1) % seg], b[(k + 1) % seg], b[k]))
        bm.faces.new(list(reversed(rows[0]))); bm.faces.new(rows[-1])
    return add(f, mat)


def bolts(n, R, z, r, mat="brass"):
    for k in range(n):
        a = 2 * math.pi * (k + 0.5) / n
        def f(bm):
            bmesh.ops.create_cone(bm, cap_ends=True, segments=6, radius1=r, radius2=r * 0.92, depth=r * 1.3, matrix=__import__("mathutils").Matrix.Translation((R * math.cos(a), R * math.sin(a), z)))
        add(f, mat, False)


def save(name):
    obs = list(bpy.data.objects)
    for o in obs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = obs[0]
    if len(obs) > 1:
        bpy.ops.object.join()
    o = bpy.context.view_layer.objects.active
    o.name = name
    md = o.modifiers.new("b", "BEVEL"); md.width = 0.006; md.segments = 2; md.limit_method = "ANGLE"
    bpy.ops.object.modifier_apply(modifier="b")
    bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT"); bpy.ops.uv.smart_project(); bpy.ops.object.mode_set(mode="OBJECT")
    bpy.ops.export_scene.fbx(filepath="%s/%s.fbx" % (OUT, name), use_selection=True, object_types={"MESH"}, mesh_smooth_type="FACE", add_leaf_bones=False, bake_anim=False)
    print(name, len(o.data.polygons)); clear()


def base():
    lathe([(0.60, -0.5), (0.60, 0.02), (0.52, 0.10), (0.50, 0.14)], "iron")
    lathe([(0.46, 0.12), (0.46, 0.20), (0.40, 0.22)], "brass")
    bolts(10, 0.545, 0.105, 0.035)


clear()
base()      # open: a low dome of glass ribs on a ring
lathe([(0.36, 0.20)] + [(0.36 * math.cos(t), 0.22 + 0.40 * math.sin(t)) for t in [math.pi / 2 * k / 12 for k in range(12)]] + [(0.02, 0.62)], "lamp")
for k in range(8):
    a = 2 * math.pi * k / 8
    def rib(bm):
        pr = []
        for i in range(13):
            t = math.pi / 2 * i / 12
            c = Vector((0.375 * math.cos(t), 0, 0.22 + 0.415 * math.sin(t))); n = Vector((math.cos(t), 0, math.sin(t)))
            pr.append([c + n * d + Vector((0, e, 0)) for d, e in ((-0.02, -0.022), (0.022, -0.022), (0.022, 0.022), (-0.02, 0.022))])
        vs = [[bm.verts.new((p.x * math.cos(a) - p.y * math.sin(a), p.x * math.sin(a) + p.y * math.cos(a), p.z)) for p in r] for r in pr]
        for p, q in zip(vs, vs[1:]):
            for j in range(4):
                bm.faces.new((p[j], p[(j + 1) % 4], q[(j + 1) % 4], q[j]))
        bm.faces.new(list(reversed(vs[0]))); bm.faces.new(vs[-1])
    add(rib, "brass", False)
lathe([(0.07, 0.58), (0.07, 0.70), (0.03, 0.76)], "brass", 24)
save("SM_MARS_pin_open")
base()      # cliff: half a drum, open to one side, a lamp in its mouth
lathe([(0.36, 0.20), (0.36, 0.62), (0.30, 0.70)], "iron")
lathe([(0.39, 0.34), (0.39, 0.40)], "brass"); lathe([(0.39, 0.56), (0.39, 0.62)], "brass")
def mouth(bm):
    bmesh.ops.create_cone(bm, cap_ends=True, segments=32, radius1=0.16, radius2=0.16, depth=0.2, matrix=__import__("mathutils").Matrix.Translation((0.31, 0, 0.48)) @ __import__("mathutils").Matrix.Rotation(math.pi / 2, 4, "Y"))
add(mouth, "lamp")
lathe([(0.10, 0.68), (0.10, 0.76), (0.02, 0.80)], "brass", 24)
save("SM_MARS_pin_cliff")
base()      # deep: a shaft head, a wheel over it
lathe([(0.30, 0.18), (0.30, 0.26), (0.20, 0.30), (0.20, 0.34)], "iron"); lathe([(0.17, 0.30), (0.17, 0.345)], "lamp")
for s in (-1, 1):
    for t in (-1, 1):
        def leg(bm):
            a, b = Vector((0.30 * s, 0.14 * t, 0.2)), Vector((0.03 * s, 0.09 * t, 0.86)); d = (b - a).normalized(); u = d.orthogonal().normalized() * 0.03; v = d.cross(u).normalized() * 0.03
            p = [[bm.verts.new(c + u * e + v * f) for e, f in ((-1, -1), (1, -1), (1, 1), (-1, 1))] for c in (a, b)]
            for j in range(4):
                bm.faces.new((p[0][j], p[0][(j + 1) % 4], p[1][(j + 1) % 4], p[1][j]))
            bm.faces.new(list(reversed(p[0]))); bm.faces.new(p[1])
        add(leg, "iron", False)
def wheel(bm):
    n, k = 48, 10
    R = [[bm.verts.new(((0.20 + 0.03 * math.cos(2 * math.pi * j / k)) * math.cos(2 * math.pi * i / n), 0.03 * math.sin(2 * math.pi * j / k), 0.86 + (0.20 + 0.03 * math.cos(2 * math.pi * j / k)) * math.sin(2 * math.pi * i / n))) for j in range(k)] for i in range(n)]
    for i in range(n):
        for j in range(k):
            bm.faces.new((R[i][j], R[(i + 1) % n][j], R[(i + 1) % n][(j + 1) % k], R[i][(j + 1) % k]))
add(wheel, "brass")
for i in range(6):
    a = math.pi * i / 6
    def spoke(bm):
        bmesh.ops.create_cone(bm, cap_ends=True, segments=10, radius1=0.014, radius2=0.014, depth=0.40, matrix=__import__("mathutils").Matrix.Translation((0, 0, 0.86)) @ __import__("mathutils").Matrix.Rotation(a, 4, "Y"))
    add(spoke, "brass")
save("SM_MARS_pin_deep")
# the ship: its own outline, on a brass needle
PROF = [(-9.0, .08), (-7.6, .9), (-6.05, 1.56), (-4.4, 2.04), (-2, 2.28), (1, 2.3), (2.8, 2.15), (4.2, 1.85), (5.3, 1.45), (6.2, 1.02), (6.9, .62), (7.4, .28)]
def hull(bm):
    n = 32; s = 0.085
    R = [[bm.verts.new((x * s, r * s * math.cos(2 * math.pi * k / n), 1.15 + r * s * math.sin(2 * math.pi * k / n))) for k in range(n)] for x, r in PROF]
    for a, b in zip(R, R[1:]):
        for k in range(n):
            bm.faces.new((a[k], b[k], b[(k + 1) % n], a[(k + 1) % n]))
    bm.faces.new(R[0]); bm.faces.new(list(reversed(R[-1])))
add(hull, "bone")
for x in (-0.30, -0.12, 0.06, 0.24):
    r = 0.085 * 2.36 - abs(x) * 0.03
    def band(bm):
        n = 48
        V = [[bm.verts.new((x + d, rr * math.cos(2 * math.pi * k / n), 1.15 + rr * math.sin(2 * math.pi * k / n))) for k in range(n)] for d, rr in ((-0.015, r - .02), (-0.015, r), (0.015, r), (0.015, r - .02))]
        for a, b in zip(V, V[1:] + V[:1]):
            for k in range(n):
                bm.faces.new((a[k], b[k], b[(k + 1) % n], a[(k + 1) % n]))
    add(band, "brass")
lathe([(0.0005, 0.0), (0.035, 0.9), (0.06, 0.98)], "brass", 24)
def lampf(bm):
    bmesh.ops.create_icosphere(bm, subdivisions=3, radius=0.07, matrix=__import__("mathutils").Matrix.Translation((0.64, 0, 1.15)))
add(lampf, "lamp")
save("SM_MARS_ship")


def moon(name, ax, seed, bowl):
    def f(bm):
        bmesh.ops.create_icosphere(bm, subdivisions=6, radius=1.0)
        import random
        r = random.Random(seed)
        cr = []
        for _ in range(170):
            v = Vector((r.gauss(0, 1), r.gauss(0, 1), r.gauss(0, 1))).normalized(); cr.append((v, 0.05 + 0.20 * r.random() ** 3))
        if bowl:
            cr.append((Vector((0.96, 0.1, 0.06)).normalized(), 0.46))
        for v in bm.verts:
            d = v.co.normalized(); h = 1 + 0.10 * noise.fractal(d * 1.3 + Vector((seed, 0, 0)), 1.0, 2.0, 4) + 0.03 * noise.fractal(d * 5, 1.0, 2.0, 4)
            for c, R in cr:
                q = (d - c).length / R
                if q < 1.5:
                    h += R * 0.22 * ((q * q - 1) if q < 1 else 0) * (1 if R < .4 else 0.9) + R * 0.07 * max(0, 1 - abs(q - 1) / 0.35)
            if name.endswith("phobos"):        # its long grooves
                h -= 0.006 * max(0, math.cos(d.y * 34 + 3 * noise.noise(d * 2))) ** 6 * (1 - abs(d.x))
            v.co = Vector((d.x * ax[0], d.y * ax[1], d.z * ax[2])) * h
    add(f, "moon"); o = bpy.data.objects[0]; o.select_set(True); bpy.context.view_layer.objects.active = o
    bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT"); bpy.ops.uv.smart_project(); bpy.ops.object.mode_set(mode="OBJECT")
    bpy.ops.export_scene.fbx(filepath="%s/%s.fbx" % (OUT, name), use_selection=True, object_types={"MESH"}, mesh_smooth_type="FACE", add_leaf_bones=False, bake_anim=False)
    print(name); clear()


# a metre here is a kilometre there, so the scale in the game is in kilometres
moon("SM_MARS_phobos", (13.4, 11.2, 9.2), 3, True)
moon("SM_MARS_deimos", (7.5, 6.1, 5.2), 11, False)
def ball(bm):
    bmesh.ops.create_icosphere(bm, subdivisions=6, radius=1.0)
add(ball, "ball"); o = bpy.data.objects[0]; o.select_set(True); bpy.context.view_layer.objects.active = o
bpy.ops.export_scene.fbx(filepath=OUT + "/SM_MARS_ball.fbx", use_selection=True, object_types={"MESH"}, mesh_smooth_type="FACE", add_leaf_bones=False, bake_anim=False)
print("THINGS OK")
