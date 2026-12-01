# Earthship for the game: runs the concept script up to its scenery, splits the moving parts, models the cockpit, bakes
# the procedural metals to textures and exports FBX + pivots.
#   blender -b --factory-startup -P Tools/earthship_export.py -- <out_dir>
import json
import math
import os
import random
import sys

import bpy
from mathutils import Vector

OUT = sys.argv[sys.argv.index("--") + 1]
HERE = os.path.dirname(os.path.abspath(__file__))
os.makedirs(OUT, exist_ok=True)
src = open(os.path.join(HERE, "earthship_concept.py"), encoding="utf-8").read()
src = src[:src.index("# ---- the world around it")]
src = src.replace('OUT, SHOTS = ARG[0], ARG[1].split(",")', 'SHOTS = []')


def sub(a, b):
    global src
    assert src.count(a) == 1, (src.count(a), a)
    src = src.replace(a, b)


sub("BOLTS = []\n", '''BOLTS = []
PARTS, PIVOT = {}, {}
EXTRA_INL = []
STROKE = ((1.38, 1.32, 0.10), (1.4, 1.2, 0.09))


def hash_(p):
    return (p.x * 37.1 + p.y * 17.3 + p.z * 5.7) % 1.0


def flush(part):
    """Everything made since the last flush belongs to this part."""
    if BOLTS:
        bm = bmesh.new()
        for p, d, r in BOLTS:
            bmesh.ops.create_cone(bm, cap_ends=True, segments=6, radius1=r, radius2=r * 0.92, depth=r * 1.5, matrix=at(p, d) @ Matrix.Rotation(hash_(p), 4, "Z"))
        me = bpy.data.meshes.new("bolts")
        bm.to_mesh(me)
        bm.free()
        o = bpy.data.objects.new("bolts", me)
        S.collection.objects.link(o)
        o.parent = SHIP
        me.materials.append(M["steel"])
        BOLTS.clear()
    for o in S.objects:
        if o.type == "MESH" and "part" not in o:
            o["part"] = part
            PARTS.setdefault(part, []).append(o)
''')
sub("# ---- snout: the star", 'flush("body")\n# ---- snout: the star')
sub("for s in (-1, 1):   # whisker rods", 'PIVOT["nose"] = tuple(NP)\nflush("nose")\nfor s in (-1, 1):   # whisker rods')
def mirror_hand():
    """Both limbs from one drawing: copy every left part with y reversed (and its faces turned back round)."""
    for part in [p for p in list(PARTS) if p in ("handL", "shoulderL", "palmL") or p.startswith("pistonL")]:
        new = part.replace("pistonL", "pistonR") if part.startswith("piston") else part[:-1] + "R"
        for o in PARTS[part]:
            me = o.data.copy()
            for q in me.vertices:
                q.co.y = -q.co.y
            me.flip_normals()
            c = o.copy()
            c.data = me
            S.collection.objects.link(c)
            c["part"] = new
            PARTS.setdefault(new, []).append(c)
        x, y, z = PIVOT[part]
        PIVOT[new] = (x, -y, z)
        if part in CUT:
            CUT[new] = [(Vector((a[0], -a[1], a[2])), Vector((b[0], -b[1], b[2])), r, q) for a, b, r, q in CUT[part]]


# The machine parts come from earthship_kit.py, the limbs built of them from earthship_limbs.py.
i = src.index("# inner skin: what shows between")
src = src[:i] + 'CUT = {}\nexec(compile(open(os.path.join(HERE, "earthship_kit.py"), encoding="utf-8").read(), "earthship_kit.py", "exec"))\n' + src[i:].replace("CUT = {}\n", "", 1)
i = src.index("# ---- hands ------")
k_ = src.index("# ---- rear wheels")
src = src[:i] + 'flush("body")\nexec(compile(open(os.path.join(HERE, "earthship_limbs.py"), encoding="utf-8").read(), "earthship_limbs.py", "exec"))\nmirror_hand()\n' + src[k_:]
src = src[:src.index("bm = bmesh.new()\nfor p, d, r in BOLTS:\n    bmesh.ops.create_icosphere(bm, subdivisions=1, radius=r, matrix=at(p, d, (1, 1, 0.65)))\nme = bpy.data.meshes.new(\"bolts\")\nbm.to_mesh(me)\nbm.free()\nbo =")] + 'flush("body")\n'
exec(compile(src, "earthship_concept.py", "exec"))

exec(compile(open(os.path.join(HERE, "earthship_cabin.py"), encoding="utf-8").read(), "earthship_cabin.py", "exec"))

exec(compile(open(os.path.join(HERE, "earthship_joints.py"), encoding="utf-8").read(), "earthship_joints.py", "exec"))

def inl():
    """The pivots, for the game."""
    v = lambda p: "FVector(%.5f, %.5f, %.5f)" % tuple(p)
    F = [j for j in JOINTS if j[0] in ("finger", "thumb")]
    W = [j for j in JOINTS if j[0] == "wristram"]
    P = [j for j in JOINTS if j[0] == "wrist"][0]
    out = ["// Written by Tools/earthship_export.py: pivots of the left fore-limb and the rest, metres, Blender axes.", "namespace ESJ {",
           "struct FFrame { FVector P, X, Z; float S; };",
           "const FVector Shoulder = %s, Wrist = %s, WristAxis = %s;" % (v(PIVOT["handL"]), v(P[1]), v(P[2])),
           "const FVector RamA[2] = { %s, %s }, RamB[2] = { %s, %s };" % (v(PIVOT["pistonL0a"]), v(PIVOT["pistonL1a"]), v(PIVOT["pistonL0b"]), v(PIVOT["pistonL1b"])),
           "const FFrame Finger[6] = { %s };" % ", ".join("{ %s, %s, %s, %.4ff }" % (v(j[1]), v(j[2]), v(j[3]), j[4]) for j in F),
           "const FVector WristA[2] = { %s, %s }, WristB[2] = { %s, %s }, PalmN = %s;" % (v(W[0][1]), v(W[1][1]), v(W[0][2]), v(W[1][2]), v(W[0][3])),
           "const FVector2D Tip(%.4f, %.4f), Anc(%.4f, %.4f);" % (TIP + ANC),
           "const float FingMin = %.1ff, FingMax = %.1ff, WristMin = %.1ff, WristMax = %.1ff;" % (FING + WRIST)]
    out += EXTRA_INL
    out += ["}", ""]
    p = os.path.join(HERE, "..", "Source", "UE5Game", "OWEarthshipJoints.inl")
    t = "\n".join(out)
    if not os.path.exists(p) or open(p, encoding="utf-8").read() != t:
        open(p, "w", encoding="utf-8", newline="\n").write(t)


inl()

# ---- bake and export ----------------------------------------------------------------------------------------------------
METALS = ["hull", "ochre", "red", "teal", "dark", "steel", "claw", "brass"]
METALS += [a + "_" + m for a in "cs" for m in METALS]
SIZE = dict(mod_rack=1024, mod_shroom=1024, mod_tank=1024, mod_bench=1024, mod_lamp=512, mod_locker=1024, dig_body=1024, dig_head=1024, prop=512, proot=1024, shocka=512, shockb=512, palmL=4096, palmR=4096, finger=2048, frama=512, framb=512, wrama=512, wramb=512, petal=4096, hatch=2048, rampwheelin=1024, rampwheelout=1024, shoulderL=2048, shoulderR=2048, body=8192, handL=4096, handR=4096, nose=2048, rollL=2048, rollR=2048, swingL=1024, swingR=1024, cabin=8192, warren=8192, door=2048, doorwheel=1024, seat=2048, helm=1024)
S.render.engine = "CYCLES"
S.cycles.device = "CPU"
S.cycles.samples = 6
S.render.threads_mode, S.render.threads = "FIXED", max(4, (os.cpu_count() or 8) - 6)
S.render.bake.margin = 8
S.render.bake.use_clear = True


def only(objs):
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]


def face_out(o, name):
    """Turn inside-out pieces the right way round: a face seen from behind is not drawn, and the hull looks hollow."""
    bm = bmesh.new()
    bm.from_mesh(o.data)
    bm.faces.ensure_lookup_table()
    done, flipped = set(), 0
    for f0 in bm.faces:
        if f0.index in done:
            continue
        st, g = [f0], []
        done.add(f0.index)
        while st:
            c = st.pop()
            g.append(c)
            for e in c.edges:
                for q in e.link_faces:
                    if q.index not in done:
                        done.add(q.index)
                        st.append(q)
        closed = all(len(e.link_faces) == 2 for f in g for e in f.edges)
        if not closed and not (name == "body" and len(g) > 1000):
            continue
        o0 = g[0].verts[0].co.copy()
        vol = 0.0
        for f in g:
            v = [p.co - o0 for p in f.verts]
            for j in range(1, len(v) - 1):
                vol += v[0].dot(v[j].cross(v[j + 1]))
        if vol < 0:
            for f in g:
                f.normal_flip()
            flipped += 1
    bm.to_mesh(o.data)
    bm.free()


def islands(me):
    """Connected groups of faces, as lists of vertex numbers, biggest first."""
    par = list(range(len(me.vertices)))

    def root(i):
        while par[i] != i:
            par[i] = par[par[i]]
            i = par[i]
        return i
    for e in me.edges:
        a, b = root(e.vertices[0]), root(e.vertices[1])
        if a != b:
            par[a] = b
    g = {}
    for v in me.vertices:
        g.setdefault(root(v.index), []).append(v.index)
    return sorted(g.values(), key=len, reverse=True)


def union(objs, part, first=False):
    """One closed skin out of many overlapping pieces: whatever is inside something else is gone, what touches is joined."""
    pieces = []
    for o in objs:
        bm = bmesh.new()
        bm.from_mesh(o.data)
        if first:
            bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-6)
            bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=1e-7)
            bmesh.ops.holes_fill(bm, edges=[e for e in bm.edges if e.is_boundary], sides=0)
        bm.to_mesh(o.data)
        bm.free()
        if first:
            face_out(o, part)
        g = islands(o.data)
        if len(g) == 1:
            pieces.append(o)
            continue
        of = {v: i for i, vs in enumerate(g) for v in vs}
        fs = [[] for _ in g]
        for p in o.data.polygons:
            fs[of[p.vertices[0]]].append(p)
        for vs, ps_ in zip(g, fs):
            if not ps_:
                continue
            at_ = {v: i for i, v in enumerate(vs)}
            me = bpy.data.meshes.new("piece")
            me.from_pydata([o.data.vertices[v].co for v in vs], [], [tuple(at_[v] for v in p.vertices) for p in ps_])
            for m_ in o.data.materials:
                me.materials.append(m_)
            for q, p in zip(me.polygons, ps_):
                q.material_index = p.material_index
            n_ = bpy.data.objects.new("piece", me)
            S.collection.objects.link(n_)
            pieces.append(n_)
        bpy.data.objects.remove(o)
    ps, bad = [], 0
    for q in pieces:
        bm = bmesh.new()
        bm.from_mesh(q.data)
        ok = len(bm.faces) > 3 and all(e.is_manifold for e in bm.edges)
        bm.free()
        if ok:
            ps.append(q)
        else:
            bad += 1
            print("NOT CLOSED", part, len(q.data.polygons), [tuple(round(c, 2) for c in q.data.vertices[0].co)] if q.data.vertices else "")
            bpy.data.objects.remove(q)
    if len(ps) == 1:
        return ps[0], bad
    ps.sort(key=lambda q: -len(q.data.polygons))
    col = bpy.data.collections.new("w")
    S.collection.children.link(col)
    for q in ps[1:]:
        col.objects.link(q)
    m = ps[0].modifiers.new("u", "BOOLEAN")
    m.operation, m.operand_type, m.collection, m.solver, m.material_mode = "UNION", "COLLECTION", col, "MANIFOLD", "TRANSFER"
    me = bpy.data.meshes.new_from_object(ps[0].evaluated_get(bpy.context.evaluated_depsgraph_get()))
    o = bpy.data.objects.new(part, me)
    S.collection.objects.link(o)
    bpy.data.batch_remove(ps)
    bpy.data.collections.remove(col)
    return o, bad


def hollow(o):
    """Closed voids inside the solid are never seen: drop their skins."""
    gone, g = [], islands(o.data)
    of = {v: i for i, vs in enumerate(g) for v in vs}
    vol = [0.0] * len(g)
    for p in o.data.polygons:
        i = of[p.vertices[0]]
        o0 = o.data.vertices[g[i][0]].co
        c = [o.data.vertices[k].co - o0 for k in p.vertices]
        for j in range(1, len(c) - 1):
            vol[i] += c[0].dot(c[j].cross(c[j + 1]))
    for i in range(1, len(g)):
        c = [o.data.vertices[k].co for k in g[i]]
        crumb = len(c) <= 12 and max((x - c[0]).length for x in c) < 0.012   # chips the union leaves
        if vol[i] < 0 or crumb:
            gone += g[i]
    if gone:
        bm = bmesh.new()
        bm.from_mesh(o.data)
        bm.verts.ensure_lookup_table()
        bmesh.ops.delete(bm, geom=[bm.verts[i] for i in gone], context="VERTS")
        bm.to_mesh(o.data)
        bm.free()


def carve(o, part, cones):
    col = bpy.data.collections.new("c")
    S.collection.children.link(col)
    tmp = []
    for a, b, ra, rb in cones:
        a, b = Vector(a), Vector(b)
        c_ = ball(a, ra, "steel", sub=5) if (b - a).length < 1e-6 else cyl(a, b, ra, "steel", r2=rb, seg=96 if ra > 0.3 else 32)
        c_.parent = None
        col.objects.link(c_)
        tmp.append(c_)
    m = o.modifiers.new("c", "BOOLEAN")
    m.operation, m.operand_type, m.collection, m.solver, m.material_mode = "DIFFERENCE", "COLLECTION", col, "MANIFOLD", "TRANSFER"
    bpy.context.view_layer.update()
    me = bpy.data.meshes.new_from_object(o.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    bpy.data.batch_remove([o] + tmp)
    bpy.data.collections.remove(col)
    g = islands(me)
    if len(g) > 1:
        print("CARVE", part, "dropped", [len(x) for x in g[1:]])
        bm = bmesh.new()
        bm.from_mesh(me)
        bm.verts.ensure_lookup_table()
        bmesh.ops.delete(bm, geom=[bm.verts[i] for vs in g[1:] for i in vs], context="VERTS")
        bm.to_mesh(me)
        bm.free()
    n_ = bpy.data.objects.new(part, me)
    S.collection.objects.link(n_)
    return n_


def weld(objs, part):
    """Union, then a short pin from anything still loose to the nearest thing it belongs to, until there is one piece."""
    n0 = len(objs)
    for o in objs:
        o.parent = None
    o, bad = union(objs, part, True)
    hollow(o)
    for turn in range(6):
        g = islands(o.data)
        if len(g) == 1:
            break
        from mathutils.kdtree import KDTree
        of = {}
        for i, vs in enumerate(g):
            for v in vs:
                of[v] = i
        n = len(o.data.vertices)
        kd = KDTree(len(g[0]))
        for v in g[0]:
            kd.insert(o.data.vertices[v].co, v)
        kd.balance()
        big = bpy.data.objects.new("big", o.data)
        pins = []
        from mathutils.bvhtree import BVHTree
        main = set(g[0])
        bvh = BVHTree.FromPolygons([v.co for v in o.data.vertices], [tuple(p.vertices) for p in o.data.polygons if p.vertices[0] in main])
        loose = g[1:]
        if part == "warren":   # a town: what stands on the ground or hangs together stands by itself; only what floats is held
            loose = [vs for vs in loose if min(o.data.vertices[v].co.z for v in vs) > -0.25]
            if not loose:
                break
            near = [(min(o.data.vertices[v].co.z for v in vs), vs) for vs in g if vs not in loose]
            solid_ = set(v for _, vs in near for v in vs)
            bvh = BVHTree.FromPolygons([v.co for v in o.data.vertices], [tuple(p.vertices) for p in o.data.polygons if p.vertices[0] in solid_])
        for vs in loose:
            c = sum((o.data.vertices[v].co for v in vs), Vector()) / len(vs)
            best = min(((bvh.find_nearest(o.data.vertices[v].co), v) for v in vs[:: max(1, len(vs) // 60)]), key=lambda q: q[0][3])
            a, b = best[0][0], o.data.vertices[best[1]].co.copy()
            size = max((o.data.vertices[v].co - c).length for v in vs)
            rr = min(0.010, max(0.002, size * 0.15))
            nb, na = o.data.vertices[best[1]].normal, best[0][1]
            e, a = b - nb * rr * 0.9, a - na * rr * 1.5
            if (e - a).length < rr * 0.3:
                a = a - na * rr
            m = cyl(a, e, rr, "steel", seg=8)
            m.parent = None
            pins.append(m)
        bpy.data.objects.remove(big)
        print("PINS", part, len(pins), "loose", [len(x) for x in g[1:9]])
        o, b2 = union([o] + pins, part)
        bad += b2
        hollow(o)
    if part in CUT:   # the room a moving neighbour needs
        o = carve(o, part, CUT[part])
    g = islands(o.data)
    bm = bmesh.new()
    bm.from_mesh(o.data)
    open_ = sum(1 for e in bm.edges if not e.is_manifold)
    for e in [e for e in bm.edges if not e.is_manifold][:6]:
        print("OPEN EDGE", part, [round(c, 3) for c in e.verts[0].co], len(e.link_faces), e.calc_length())
    bm.free()
    only([o])
    bpy.ops.object.shade_smooth_by_angle(angle=math.radians(38))
    print("WELD", part, "from", n0, "pieces ->", len(g), "open edges", open_, "dropped", bad, "faces", len(o.data.polygons), flush=True)
    return o, dict(islands=len(g), open=open_, dropped=bad)


def bake(o, name, size):
    only([o])
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=0.0006)
    bpy.ops.object.mode_set(mode="OBJECT")
    for ch, kind in (("base", "Base Color"), ("rough", "Roughness"), ("metal", "Metallic"), ("normal", None)):
        sz = size if ch in ("base", "normal") else size // 2
        img = bpy.data.images.new(f"{name}_{ch}", sz, sz, alpha=False, is_data=ch != "base")
        undo = []
        for ms in o.material_slots:
            m = ms.material
            n, l = m.node_tree.nodes, m.node_tree.links
            t = n.new("ShaderNodeTexImage")
            t.image = img
            n.active = t
            undo.append((n, t))
            if kind:
                out = n["Material Output"]
                e = n.new("ShaderNodeEmission")
                s = n["Principled BSDF"].inputs[kind]
                if s.links:
                    l.new(s.links[0].from_socket, e.inputs["Color"])
                else:
                    c = s.default_value
                    e.inputs["Color"].default_value = tuple(c) if hasattr(c, "__len__") else (c, c, c, 1)
                l.new(e.outputs[0], out.inputs["Surface"])
                undo.append((n, e))
        bpy.ops.object.bake(type="EMIT" if kind else "NORMAL", use_clear=True, margin=8)
        for n, x in undo:
            n.remove(x)
        for ms in o.material_slots:
            n, l = ms.material.node_tree.nodes, ms.material.node_tree.links
            l.new(n["Principled BSDF"].outputs[0], n["Material Output"].inputs["Surface"])
        img.filepath_raw = os.path.join(OUT, f"{name}_{ch}.png")
        img.file_format = "PNG"
        img.save()
        bpy.data.images.remove(img)
    m = bpy.data.materials.new("baked_" + name)
    o.data.materials.clear()
    o.data.materials.append(m)
    for p in o.data.polygons:
        p.material_index = 0


info = {}
ONLY = [x for x in os.environ.get("PARTS", "").split(",") if x]
if ONLY and os.path.exists(os.path.join(OUT, "earthship.json")):
    info = json.load(open(os.path.join(OUT, "earthship.json")))
for part, objs in PARTS.items():
    if ONLY and part not in ONLY:
        continue
    only(objs)
    bpy.ops.object.convert(target="MESH")
    o, rep = weld(list(bpy.context.selected_objects), part) if part not in ("eyepane", "colcabin", "colbody") else (None, None)
    groups = {True: [], False: []}
    if o:
        # What is painted metal is baked; the rest keeps its plain material. Parted for the bake, joined again after.
        mi = [ms.material.name in METALS for ms in o.material_slots]
        only([o])
        S.tool_settings.mesh_select_mode = (False, False, True)
        if any(mi) and not all(mi):
            bpy.ops.object.mode_set(mode="EDIT")
            bpy.ops.mesh.select_all(action="DESELECT")
            bpy.ops.object.mode_set(mode="OBJECT")
            for p in o.data.polygons:
                p.select = not mi[p.material_index]
            if any(p.select for p in o.data.polygons):
                bpy.ops.object.mode_set(mode="EDIT")
                bpy.ops.mesh.separate(type="SELECTED")
                bpy.ops.object.mode_set(mode="OBJECT")
        for q in list(bpy.context.selected_objects):
            only([q])
            bpy.ops.object.material_slot_remove_unused()
            kinds = {ms.material.name in METALS for ms in q.material_slots}
            assert len(kinds) == 1, (part, [ms.material.name for ms in q.material_slots])
            groups[kinds.pop()].append(q)
    else:
        for o in bpy.context.selected_objects:
            o.parent = None
            groups[o.material_slots[0].material.name in METALS].append(o)
    out = []
    for metalish, g in groups.items():
        if not g:
            continue
        only(g)
        if len(g) > 1:
            bpy.ops.object.join()
        o = bpy.context.view_layer.objects.active
        if part.startswith("col"):   # both sides, so that nothing depends on which way a face looks
            bm = bmesh.new()
            bm.from_mesh(o.data)
            bmesh.ops.triangulate(bm, faces=bm.faces)
            bm.to_mesh(o.data)
            bm.free()
        elif rep is None:
            face_out(o, part)
        if metalish:
            bake(o, part, SIZE.get(part, 1024))
        out.append(o)
    only(out)
    if len(out) > 1:
        for o in out:
            if not o.data.uv_layers:
                o.data.uv_layers.new(name="UVMap")
            o.data.uv_layers[0].name = "UVMap"
        bpy.ops.object.join()
    o = bpy.context.view_layer.objects.active
    pv = Vector(PIVOT.get(part, (0, 0, 0)))
    for q in o.data.vertices:
        q.co -= pv
    o.name = part
    only([o])
    bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, f"SM_ES_{part}.fbx"), use_selection=True, mesh_smooth_type="FACE", use_tspace=True, axis_forward="-Z", axis_up="Y", apply_unit_scale=True, bake_space_transform=True, add_leaf_bones=False)
    info[part] = dict(weld=rep, pivot=list(pv), slots=[s.material.name for s in o.material_slots], tris=len(o.data.loop_triangles) or sum(len(p.vertices) - 2 for p in o.data.polygons))
    print("PART", part, info[part])
json.dump(info, open(os.path.join(OUT, "earthship.json"), "w"), indent=1)
print("EXPORT OK")
