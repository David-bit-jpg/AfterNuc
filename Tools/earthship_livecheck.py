# Exported FBX files in the transforms logged from the running game (left and right, every copy).
import bpy, json, math, sys
from mathutils import Vector, Matrix, Quaternion
from mathutils.bvhtree import BVHTree
H = 'C:/Users/jiang/AppData/Local/Temp/claude/68092125180b34f1/3a6b0c59-0f69-475f-a113-8e16693059c7/scratchpad/pose.jsonl'
D = [json.loads(l) for l in open(H)]
X = 'D:/GameDev/UE5Game/Art/Earthship/export/'
bpy.ops.wm.read_factory_settings(use_empty=True)
import bmesh
M = {}
for n in sorted({q[0] for q in D[0]}) + ['SM_ES_cabin']:
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    bpy.ops.import_scene.fbx(filepath=X + n + '.fbx')
    o = [q for q in bpy.data.objects if q.type == 'MESH'][0]
    bm = bmesh.new(); bm.from_mesh(o.data); bmesh.ops.triangulate(bm, faces=bm.faces); bm.to_mesh(o.data); bm.free()
    M[n] = ([o.matrix_world @ v.co for v in o.data.vertices], [tuple(p.vertices) for p in o.data.polygons])
S = Matrix.Diagonal((1, -1, 1))
bd, cb = BVHTree.FromPolygons(*M['SM_ES_body']), BVHTree.FromPolygons(*M['SM_ES_cabin'])
tot = {}
for f, d in enumerate(D):
    t = {'body': bd, 'cabin': cb}
    for i, q in enumerate(d):
        if q[0] == 'SM_ES_body':
            continue
        R = S @ Quaternion((q[7], q[4], q[5], q[6])).to_matrix() @ S * q[8]
        at = Vector((q[1], -q[2], q[3])) / 100
        t['%s#%d' % (q[0][6:], i)] = BVHTree.FromPolygons([at + R @ v for v in M[q[0]][0]], M[q[0]][1])
    k = [x for x in t if not x.startswith('col')]
    for i, a in enumerate(k):
        for b in k[i + 1:]:
            hh = t[a].overlap(t[b]); h = len(hh)
            if h:
                if a == 'body' and 'shock' in b and f == 0:
                    V, F = M['SM_ES_body']; print('AT', b, sorted({tuple(round(sum(V[i][c] for i in F[q]) / 3, 2) for c in range(3)) for q, _ in hh})[:8])
                r = tot.setdefault(a + ' / ' + b, [0, 0, f]); r[0] += 1; r[1] = max(r[1], h)
print('LIVE frames', len(D), 'parts', len(D[0]), 'HITS', len(tot))
for k, v in sorted(tot.items(), key=lambda z: -z[1][1])[:20]:
    print('LIVEHIT', k, v)
