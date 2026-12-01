# Seat, helm (through its whole travel), glass, hatch and cabin against each other, and the town welded. Run: blender -b -P this
import os, sys, math
E = 'D:/GameDev/UE5Game/Tools/earthship_export.py'
src = open(E, encoding='utf-8').read()
i = src.index('info = {}\nONLY')
sys.argv = ['x', '--', 'D:/GameDev/UE5Game/Art/Earthship/export']
g = {'__name__': 'x', '__file__': E}
exec(compile(src[:i], 'x', 'exec'), g)
import bpy
from mathutils import Vector, Matrix
from mathutils.bvhtree import BVHTree
M = {}
for p in os.environ.get('WHICH', 'cabin,helm,seat,eyepane,hatch,warren').split(','):
    g['only'](g['PARTS'][p])
    bpy.ops.object.convert(target='MESH')
    if p == 'eyepane':
        o = bpy.context.selected_objects[0]
        M[p] = ([o.matrix_world @ v.co for v in o.data.vertices], [tuple(q.vertices) for q in o.data.polygons])
        continue
    o, rep = g['weld'](list(bpy.context.selected_objects), p)
    import bmesh as _b
    bm_ = _b.new(); bm_.from_mesh(o.data); _b.ops.triangulate(bm_, faces=bm_.faces); bm_.to_mesh(o.data); bm_.free()
    M[p] = ([v.co.copy() for v in o.data.vertices], [tuple(q.vertices) for q in o.data.polygons])
P = g['PIVOT']


def T(p, R=Matrix.Identity(3)):
    V, F = M[p]
    at = Vector(P.get(p, (0, 0, 0)))
    return BVHTree.FromPolygons([at + R @ (v - at) for v in V], F)


tot = 0


def hit(a, ta, b, tb, tag):
    global tot
    n = ta.overlap(tb)
    if n:
        tot += len(n)
        V, F = M[a]
        print('HIT', a, b, tag, len(n), sorted({tuple(round(c, 2) for c in V[F[q][0]]) for q, _ in n})[:8])


S = {p: T(p) for p in M}
for a, b in (('seat', 'cabin'), ('eyepane', 'cabin'), ('seat', 'eyepane'), ('hatch', 'cabin')):
    hit(a, S[a], b, S[b], 'rest')
for pit in (-7, -3.5, 0, 3.5, 7):
    for roll in (-34, -20, -10, 0, 10, 20, 34):
        h = T('helm', Matrix.Rotation(math.radians(pit), 3, 'Y') @ Matrix.Rotation(math.radians(roll), 3, 'X'))
        for b in ('cabin', 'seat', 'eyepane'):
            hit('helm', h, b, S[b], (pit, roll))
print('INNER TOTAL', tot)
