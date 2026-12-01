# Tileable ground textures made of real geometry: "broken" = freshly dug earth, "sand" = wind-packed desert.
#   blender -b --factory-startup -P Tools/earth_ground.py -- <out_dir>
# A 4 m tile is modelled (everything that crosses an edge is repeated on the other side) and rendered straight down.
import math
import os
import random
import sys

import bmesh
import bpy
from mathutils import Euler, Matrix, Vector, noise

OUT = sys.argv[sys.argv.index("--") + 1]
L = 4.0
TAU = 2 * math.pi


def per(x, y, f, seed, oct=5):
    """Noise that repeats every tile (walked on a torus)."""
    s, a, t = 0.0, 0.5, 1.0
    for o in range(oct):
        r = f * t * L / TAU
        u, v = x / L * TAU, y / L * TAU
        p = Vector((r * math.cos(u) + seed, r * math.sin(u) + r * math.cos(v) * 0.73, r * math.sin(v) + seed * 2 + o * 5.1))
        s += a * noise.noise(p)
        a *= 0.55
        t *= 2
    return s


def scene(kind):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    S = bpy.context.scene
    random.seed(11)
    m = bpy.data.materials.new("e")
    m.use_nodes = True
    n, l = m.node_tree.nodes, m.node_tree.links
    at = n.new("ShaderNodeVertexColor")
    at.layer_name = "Col"
    em = n.new("ShaderNodeEmission")
    l.new(at.outputs[0], em.inputs[0])
    mats = [m]
    N = 640

    def h(x, y):
        if kind == "sand":
            w = per(x, y, 0.35, 3, 3)
            rip = math.sin((x / L * 7 + y / L * 3 + w * 0.8) * TAU)
            return 0.030 * w + 0.011 * rip * (0.6 + w) + 0.012 * per(x, y, 6, 9, 4)
        if kind == "rock":
            w = per(x, y, 0.7, 4, 6)
            cr = 1 - min(1.0, abs(per(x, y, 1.5, 14, 5)) * 9)
            led = math.floor((per(x, y, 0.9, 31, 5) * 0.9 + 0.5) * 9) / 9
            return 0.20 * w + 0.20 * led + 0.045 * per(x, y, 7, 8, 5) - 0.10 * max(0.0, cr) ** 2
        return 0.16 * per(x, y, 0.8, 1, 6) + 0.05 * (1 - abs(per(x, y, 3.2, 5, 4)) * 2)

    def col(z, k, c):
        if kind == "sand":
            a, b = Vector((0.235, 0.140, 0.078)), Vector((0.345, 0.225, 0.135))
        elif kind == "rock":
            a, b = Vector((0.075, 0.058, 0.047)), Vector((0.235, 0.190, 0.150))
        else:
            a, b = Vector((0.045, 0.024, 0.013)), Vector((0.155, 0.085, 0.045))
        t = max(0.0, min(1.0, 0.5 + k))
        return tuple((a.lerp(b, t)) * c) + (1.0,)
    bm = bmesh.new()
    lay = bm.loops.layers.color.new("Col")
    vs = [[bm.verts.new(((i / N - 0.5) * L, (j / N - 0.5) * L, h((i / N - 0.5) * L, (j / N - 0.5) * L))) for j in range(N + 1)] for i in range(N + 1)]
    vc = {}
    for i in range(N + 1):
        for j in range(N + 1):
            p = vs[i][j].co
            vc[vs[i][j]] = col(p.z, per(p.x, p.y, 1.6, 21, 6) * 1.1 + p.z * (2.4 if kind != "sand" else 6), 1.0)
    for i in range(N):
        for j in range(N):
            f = bm.faces.new((vs[i][j], vs[i + 1][j], vs[i + 1][j + 1], vs[i][j + 1]))
            f.smooth = True
            for lp in f.loops:
                lp[lay] = vc[lp.vert]
    protos = []
    for k in range(9):
        b = bmesh.new()
        bmesh.ops.create_icosphere(b, subdivisions=3, radius=1)
        cuts = [(Vector((random.gauss(0, 1), random.gauss(0, 1), random.gauss(0, 1))).normalized(), random.uniform(0.62, 0.95)) for _ in range(10)]
        for v in b.verts:
            d = v.co.normalized()
            r = min([1.0] + [q / d.dot(nm) for nm, q in cuts if d.dot(nm) > 0.1])
            v.co = d * r * (1 + 0.16 * noise.fractal(d * 2.6 + Vector((k * 9, 0, 0)), 1.0, 2.1, 5))
        b.verts.ensure_lookup_table()
        protos.append(([v.co.copy() for v in b.verts], [[v.index for v in f.verts] for f in b.faces]))
        b.free()
    cnt = 260 if kind == "sand" else 0 if kind == "rock" else 5200
    for _ in range(cnt):
        x, y = random.uniform(-L / 2, L / 2), random.uniform(-L / 2, L / 2)
        r = (0.006 + 0.035 * random.random() ** 5) if kind == "sand" else (0.010 + 0.17 * random.random() ** 7)
        z = h(x, y) + r * random.uniform(-0.1, 0.55)
        rot = Euler([random.uniform(0, 6.3) for _ in range(3)]).to_matrix()
        pv, pf = random.choice(protos)
        k = random.uniform(-0.45, 0.4)
        for dx in (-L, 0, L):
            for dy in (-L, 0, L):
                if abs(x + dx) > L / 2 + r * 1.3 or abs(y + dy) > L / 2 + r * 1.3:
                    continue
                nv = [bm.verts.new(rot @ p * r + Vector((x + dx, y + dy, z))) for p in pv]
                for q in pf:
                    f = bm.faces.new([nv[i] for i in q])
                    f.smooth = r < 0.04
                    for lp in f.loops:
                        pz = (lp.vert.co.z - z) / r
                        lp[lay] = col(0, k + 0.25 * pz + 0.25 * noise.noise(lp.vert.co * 9), 1.0)
    me = bpy.data.meshes.new("g")
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new("g", me)
    S.collection.objects.link(o)
    me.materials.append(m)
    cam = bpy.data.cameras.new("c")
    cam.type, cam.ortho_scale = "ORTHO", L
    c = bpy.data.objects.new("c", cam)
    S.collection.objects.link(c)
    c.location = (0, 0, 6)
    S.camera = c
    S.render.engine = "CYCLES"
    S.cycles.device, S.cycles.samples, S.cycles.use_denoising = "CPU", 24, False
    S.cycles.pixel_filter_type = "BOX"
    S.render.resolution_x = S.render.resolution_y = 2048
    S.render.threads_mode, S.render.threads = "FIXED", max(4, (os.cpu_count() or 8) - 6)
    S.view_settings.view_transform = "Standard"
    w = bpy.data.worlds.new("w")
    S.world = w
    geo = n.new("ShaderNodeNewGeometry")
    out = n["Material Output"]

    def shot(name, sock, raw):
        l.new(sock, out.inputs["Surface"])
        S.view_settings.view_transform = "Raw" if raw else "Standard"
        S.render.filepath = os.path.join(OUT, f"ground_{kind}_{name}.png")
        bpy.ops.render.render(write_still=True)
    # colour with the dark between clods worked in
    ao = n.new("ShaderNodeAmbientOcclusion")
    ao.inputs["Distance"].default_value = 0.22 if kind != "sand" else 0.05
    ao.samples = 8
    pw = n.new("ShaderNodeMath")
    pw.operation = "POWER"
    pw.inputs[1].default_value = 1.35
    l.new(ao.outputs["AO"], pw.inputs[0])
    mx = n.new("ShaderNodeMix")
    mx.data_type, mx.blend_type = "RGBA", "MULTIPLY"
    mx.inputs[0].default_value = 1.0
    l.new(at.outputs[0], mx.inputs[6])
    l.new(pw.outputs[0], mx.inputs[7])
    e2 = n.new("ShaderNodeEmission")
    l.new(mx.outputs[2], e2.inputs[0])
    shot("base", e2.outputs[0], False)
    ma = n.new("ShaderNodeVectorMath")
    ma.operation = "MULTIPLY_ADD"
    ma.inputs[1].default_value, ma.inputs[2].default_value = (0.5, 0.5, 0.5), (0.5, 0.5, 0.5)
    l.new(geo.outputs["Normal"], ma.inputs[0])
    e3 = n.new("ShaderNodeEmission")
    l.new(ma.outputs[0], e3.inputs[0])
    shot("normal", e3.outputs[0], True)
    sp = n.new("ShaderNodeSeparateXYZ")
    l.new(geo.outputs["Position"], sp.inputs[0])
    mr = n.new("ShaderNodeMapRange")
    mr.inputs[1].default_value, mr.inputs[2].default_value = (-0.18, 0.32) if kind != "sand" else (-0.06, 0.08)
    l.new(sp.outputs["Z"], mr.inputs[0])
    e4 = n.new("ShaderNodeEmission")
    l.new(mr.outputs[0], e4.inputs[0])
    shot("height", e4.outputs[0], True)
    print("GROUND", kind)


for k in (os.environ.get("KINDS") or "broken,sand,rock").split(","):
    scene(k)
