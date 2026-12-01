# The land as meshes: 16 tiles near at 16 m, 16 far at 128 m, sunk by the curve of the planet; and the planet itself.
# Run: blender -b --factory-startup -P Tools/mars_mesh.py
import os, numpy as np, bpy
ROOT = "D:/GameDev/UE5Game"
OUT = ROOT + "/Art/Mars/mesh"
os.makedirs(OUT, exist_ok=True)
R = 3389500.0


def put(name, V, F, UV):
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    m = bpy.data.meshes.new(name)
    m.vertices.add(len(V)); m.vertices.foreach_set("co", V.astype(np.float32).ravel())
    k = F.shape[1]
    m.loops.add(F.size); m.loops.foreach_set("vertex_index", F.astype(np.int32).ravel())
    m.polygons.add(len(F)); m.polygons.foreach_set("loop_start", np.arange(0, F.size, k, dtype=np.int32))
    m.polygons.foreach_set("loop_total", np.full(len(F), k, dtype=np.int32))
    m.polygons.foreach_set("use_smooth", np.ones(len(F), dtype=bool))
    u = m.uv_layers.new(name="UVMap"); u.data.foreach_set("uv", UV[F.ravel()].astype(np.float32).ravel())
    m.update(); m.validate()
    m.materials.append(bpy.data.materials.get("land") or bpy.data.materials.new("land"))
    o = bpy.data.objects.new(name, m); bpy.context.scene.collection.objects.link(o)
    o.select_set(True); bpy.context.view_layer.objects.active = o
    bpy.ops.export_scene.fbx(filepath="%s/%s.fbx" % (OUT, name), use_selection=True, object_types={"MESH"}, mesh_smooth_type="FACE", add_leaf_bones=False, bake_anim=False, axis_forward="-Z", axis_up="Y")
    print(name, len(V), len(F))


def land(file, n, span, cells, name, hole):
    H = np.fromfile(ROOT + "/Data/" + file, "<f4").reshape(n, n)
    a = np.linspace(-span / 2, span / 2, n)
    for ty in range(cells):
        for tx in range(cells):
            s = (n - 1) // cells
            iy, ix = np.arange(ty * s, ty * s + s + 1), np.arange(tx * s, tx * s + s + 1)
            X, Y = np.meshgrid(a[ix], a[iy])
            Z = H[np.ix_(iy, ix)] - (X ** 2 + Y ** 2) / (2 * R)
            V = np.stack([X, -Y, Z], -1).reshape(-1, 3)
            UV = np.stack([X / span + 0.5, 1 - (Y / span + 0.5)], -1).reshape(-1, 2)
            q = np.arange((s + 1) ** 2).reshape(s + 1, s + 1)
            F = np.stack([q[:-1, :-1], q[1:, :-1], q[1:, 1:], q[:-1, 1:]], -1).reshape(-1, 4)
            if hole:
                c = V[F].mean(1)
                F = F[np.maximum(np.abs(c[:, 0]), np.abs(c[:, 1])) > hole]
            if len(F):
                use = np.unique(F); back = np.full(len(V), -1); back[use] = np.arange(len(use))
                put("SM_MARS_%s_%d_%d" % (name, tx, ty), V[use], back[F], UV[use])


land("mars_site.bin", 2049, 32768.0, 4, "site", 0)
land("mars_far.bin", 1025, 131072.0, 4, "far", 16256.0)
# the planet, a little under the true radius so that it never pokes through the land; a metre here is a kilometre there
n, m = 512, 256
lo, la = np.meshgrid(np.linspace(-np.pi, np.pi, n + 1), np.linspace(-np.pi / 2, np.pi / 2, m + 1))
V = np.stack([np.cos(la) * np.cos(lo), -np.cos(la) * np.sin(lo), np.sin(la)], -1).reshape(-1, 3) * 3389.5
UV = np.stack([lo / (2 * np.pi) + 0.5, la / np.pi + 0.5], -1).reshape(-1, 2)
q = np.arange((n + 1) * (m + 1)).reshape(m + 1, n + 1)
F = np.stack([q[:-1, :-1], q[1:, :-1], q[1:, 1:], q[:-1, 1:]], -1).reshape(-1, 4)
put("SM_MARS_globe", V, F, UV)
print("MESH OK")
