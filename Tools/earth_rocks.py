# Clods, boulders and a hanging root for the soil: blender -b --factory-startup -P Tools/earth_rocks.py -- <out_dir>
import os
import random
import sys

import bmesh
import bpy
from mathutils import Vector, noise

OUT = sys.argv[sys.argv.index("--") + 1]
bpy.ops.wm.read_factory_settings(use_empty=True)


def out(name, bm):
    uv = bm.loops.layers.uv.new("UVMap")
    for f in bm.faces:
        f.smooth = True
        for l in f.loops:
            l[uv].uv = (l.vert.co.x, l.vert.co.y)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    me.materials.append(bpy.data.materials.get("earth") or bpy.data.materials.new("earth"))
    bpy.ops.object.select_all(action="DESELECT")
    o.select_set(True)
    bpy.context.view_layer.objects.active = o
    bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, f"SM_ES_{name}.fbx"), use_selection=True, mesh_smooth_type="FACE", axis_forward="-Z", axis_up="Y", bake_space_transform=True)


def rock(name, seed, sub, rough, flat):
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=sub, radius=0.5)
    sd = Vector((seed * 7.1, seed * 3.3, seed))
    for v in bm.verts:
        d = v.co.normalized()
        # facets: the ball is cut by random planes, then roughened
        r = 0.5
        random.seed(seed)
        for _ in range(11):
            n = Vector((random.gauss(0, 1), random.gauss(0, 1), random.gauss(0, 1))).normalized()
            c = d.dot(n)
            if c > 0.05:
                r = min(r, random.uniform(0.34, 0.47) / c)
        r *= 1 + rough * noise.fractal(d * 3 + sd, 1.0, 2.1, 6)
        v.co = d * r
        v.co.z *= flat
    out(name, bm)


rock("clod", 3, 4, 0.10, 0.85)
rock("boulder", 8, 6, 0.07, 0.8)
rock("boulder2", 21, 6, 0.09, 1.0)
bm = bmesh.new()
random.seed(5)


def branch(p, d, r, n, depth):
    pts = [p]
    for _ in range(n):
        d = (d + Vector((random.gauss(0, 0.28), random.gauss(0, 0.28), random.gauss(0, 0.18)))).normalized()
        pts.append(pts[-1] + d * 0.16)
    rings = []
    for i, q in enumerate(pts):
        t = (pts[min(i + 1, n)] - pts[max(i - 1, 0)]).normalized()
        s = t.orthogonal().normalized()
        u = t.cross(s)
        rr = r * (1 - 0.85 * i / n)
        import math
        rings.append([bm.verts.new(q + (s * math.cos(a * 0.8976) + u * math.sin(a * 0.8976)) * rr * (1 + 0.2 * noise.noise(q * 9))) for a in range(7)])
    for a, b in zip(rings, rings[1:]):
        for k in range(7):
            bm.faces.new((a[k], a[(k + 1) % 7], b[(k + 1) % 7], b[k]))
    if depth:
        for _ in range(4):
            i = random.randint(2, n - 2)
            branch(pts[i], (d + Vector((random.gauss(0, 0.9), random.gauss(0, 0.9), -0.2))).normalized(), r * (1 - 0.8 * i / n) * 0.6, max(5, n - 6), depth - 1)


branch(Vector((0, 0, 0)), Vector((0, 0, -1)), 0.07, 16, 2)
out("root", bm)
print("ROCKS OK")
