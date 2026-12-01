# Every module in every socket it fits, dropping in, turning and locked: against the cabin and against its neighbours. Run: blender -b -P this
import bpy, bmesh, re, math
from mathutils import Vector, Matrix
from mathutils.bvhtree import BVHTree
X = 'D:/GameDev/UE5Game/Art/Earthship/export/'
bpy.ops.wm.read_factory_settings(use_empty=True)
FL, WL = ['rack', 'shroom', 'tank', 'bench'], ['lamp', 'locker']
M = {}
for n in ['cabin', 'helm', 'seat'] + ['mod_' + k for k in FL + WL]:
    for o in list(bpy.data.objects): bpy.data.objects.remove(o)
    bpy.ops.import_scene.fbx(filepath=X + 'SM_ES_%s.fbx' % n)
    o = [q for q in bpy.data.objects if q.type == 'MESH'][0]
    bm = bmesh.new(); bm.from_mesh(o.data); bmesh.ops.triangulate(bm, faces=bm.faces); bm.to_mesh(o.data); bm.free()
    M[n] = ([o.matrix_world @ v.co for v in o.data.vertices], [tuple(p.vertices) for p in o.data.polygons])
t = open('D:/GameDev/UE5Game/Source/UE5Game/OWEarthshipJoints.inl').read()
t = t[t.index('Sock[16][3]'):]; t = t[:t.index(';')]
v = [Vector(map(float, m)) for m in re.findall(r'FVector\(([-\d.]+), ([-\d.]+), ([-\d.]+)\)', t)]
S = Matrix.Diagonal((1, -1, 1))
def at(n, i, turn):
    p, x, z = (S @ v[3 * i + k] for k in range(3))
    sm = lambda a, b, q: (lambda u: u * u * (3 - 2 * u))(max(0, min(1, (q - a) / (b - a))))
    dn, tw = sm(0, .45, turn), sm(.45, 1, turn)
    y = z.cross(x); R = Matrix((x, y, z)).transposed()
    R = S @ (Matrix.Rotation(math.radians(13 * (1 - tw)), 3, z) @ R) @ S
    o = S @ (p + z * (.066 * (1 - dn) + .004 * (1 - tw)))
    return BVHTree.FromPolygons([o + R @ q for q in M[n][0]], M[n][1]), [o + R @ q for q in M[n][0]]
cab = BVHTree.FromPolygons(*M['cabin'])
T = {}
for i in range(16):
    for n in (FL if i < 8 else WL):
        r = []
        for q in (0, .2, .45, .6, .8, 1):
            b, V = at('mod_' + n, i, q)
            h = b.overlap(cab)
            F = M['mod_' + n][1]
            r.append(len(h))
            if h and n == "rack": CF = M["cabin"][1]; CV = M["cabin"][0]; print("   at", n, i, q, sorted({tuple(round(float(c), 3) for c in (S @ v[3*i] - b_).to_tuple()) for b_ in [S @ S @ S @ V[F[a][0]] for a, _ in h]})[:4], sorted({tuple(round(c, 3) for c in CV[CF[d][0]] - v[3*i]) for _, d in h})[:6])
            if q == 1: T[i, n] = b
        if any(r): print('HIT', n, 'socket', i, r)
k = list(T); c = 0
for a in range(len(k)):
    for b in range(a):
        if k[a][0] != k[b][0]:
            h = len(T[k[a]].overlap(T[k[b]]))
            if h: c += 1; print('PAIR', k[a], k[b], h)
print('MOD END pairs', c)
