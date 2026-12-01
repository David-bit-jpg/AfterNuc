# Sweep of every moving joint on the welded + carved parts (no bake). Counts crossing face pairs, per pair of parts.
import os, sys, math
E='D:/GameDev/UE5Game/Tools/earthship_export.py'
src=open(E,encoding='utf-8').read(); i=src.index('info = {}\nONLY')
sys.argv=['x','--','D:/GameDev/UE5Game/Art/Earthship/export']
g={'__name__':'x','__file__':E}; exec(compile(src[:i],'x','exec'),g)
import bpy
from mathutils import Vector, Matrix
from mathutils.bvhtree import BVHTree
W=['body','nose','cabin','handL','shoulderL','palmL','finger','frama','framb','wrama','wramb','pistonL0a','pistonL0b','pistonL1a','pistonL1b','petal','hatch','rampwheelout','swingL','swingR','rollL','rollR']
M={}
for p in W:
    g['only'](g['PARTS'][p]); bpy.ops.object.convert(target='MESH')
    if p in('cabin','petal','hatch','rampwheelout') :
        V,F=[],[]
        for o in bpy.context.selected_objects:
            n=len(V); V+=[o.matrix_world@v.co for v in o.data.vertices]; F+=[tuple(n+k for k in q.vertices) for q in o.data.polygons]
        M[p]=(V,F); continue
    o,rep=g['weld'](list(bpy.context.selected_objects),p)
    import bmesh as _b
    bm_ = _b.new(); bm_.from_mesh(o.data); _b.ops.triangulate(bm_, faces=bm_.faces); bm_.to_mesh(o.data); bm_.free()
    M[p]=([v.co.copy() for v in o.data.vertices],[tuple(q.vertices) for q in o.data.polygons])
P=g['PIVOT']; S1=Vector(P['handL']); I=Matrix.Identity(3)
def T(p,R=I,at=Vector(),to=None):
    to=at if to is None else to
    V,F=M[p]; return BVHTree.FromPolygons([to+R@(v-at) for v in V],F)
st={p:T(p) for p in W}
tot={}
def hit(a,ta,b,tb,tag):
    n=ta.overlap(tb)
    if n:
        t=tot.setdefault(a+'/'+b,[0,0,set(),None]); t[0]+=1; t[1]=max(t[1],len(n))
        V,F=M[a.replace('RIGHT ','')]
        for q,_ in n: t[2].add(tuple(round(x,1) for x in V[F[q][0]]))
        t[3]=t[3] or tag
J=g['JOINTS']; FJ=[j for j in J if j[0] in('finger','thumb')]; WJ=[j for j in J if j[0]=='wristram']; WR=[j for j in J if j[0]=='wrist'][0]
W0=Vector(WR[1]); TIP,ANC=g['TIP'],g['ANC']
def basis(x,z):
    x=x.normalized(); y=z.cross(x).normalized(); z=x.cross(y); return Matrix((x,y,z)).transposed()
def limb(idx):
    """Every part of the left limb in this pose: name -> (mesh, rotation, at, scale)."""
    ha,dr=g['POSES'][idx]; gr=g['GRIPS'][idx]
    out={'handL':('handL',ha,S1-ha@S1),'shoulderL':('shoulderL',dr,S1-dr@S1)}
    for k in (0,1):
        A,B=Vector(P['pistonL%da'%k]),Vector(P['pistonL%db'%k]); e=S1+ha@(B-S1); R=(B-A).rotation_difference(e-A).to_matrix()
        out['pistonL%da'%k]=('pistonL%da'%k,R,A-R@A); out['pistonL%db'%k]=('pistonL%db'%k,R,e-R@B)
    Rw=ha@Matrix.Rotation(math.radians(g['ang'](gr,*g['WRIST'])),3,WR[2]); Wp=S1+ha@(W0-S1)
    pm=lambda p: Wp+Rw@(Vector(p)-W0)
    out['palmL']=('palmL',Rw,Wp-Rw@W0)
    for i,(nm,p,x,z,sc) in enumerate(FJ):
        B0=basis(Vector(x),Vector(z)); a=g['ang'](gr,*g['FING'])
        R=Rw@B0@Matrix.Rotation(math.radians(a),3,'Y'); at=pm(p)
        out['finger%d'%i]=('finger',R*sc,at)
        T_=at+R@Vector((TIP[0],0,TIP[1]))*sc; A_=at+Rw@B0@Vector((ANC[0],0,ANC[1]))*sc; zz=Rw@B0@Vector((0,0,1))
        out['frama%d'%i]=('frama',basis(T_-A_,zz)*sc,A_); out['framb%d'%i]=('framb',basis(A_-T_,zz)*sc,T_)
    for i,(nm,a,b,pn) in enumerate(WJ):
        A_=S1+ha@(Vector(a)-S1); B_=pm(b); zz=ha@-Vector(pn)
        out['wrama%d'%i]=('wrama',basis(B_-A_,zz),A_); out['wramb%d'%i]=('wramb',basis(A_-B_,zz),B_)
    return out
def tree(q,mir=False):
    m,R,at=q; V,F=M[m]; vv=[at+R@v for v in V]
    return BVHTree.FromPolygons([Vector((v.x,-v.y,v.z)) for v in vv] if mir else vv,F)
n=0
base=lambda a:a.rstrip('0123456789') if a[:3] in('fin','fra','wra') else a
for idx in range(0,len(g['POSES']),int(os.environ.get('STEP','1'))):
    L=limb(idx); t={a:tree(q) for a,q in L.items()}; ks=list(t)
    for x,a in enumerate(ks):
        for b in ks[x+1:]:
            h=t[a].overlap(t[b])
            if h:
                k=a+'/'+b; r=tot.setdefault(k,[0,0,set(),None]); r[0]+=1; r[1]=max(r[1],len(h)); r[3]=r[3] or (idx,round(g['GRIPS'][idx],2))
                V,F=M[L[a][0]]
                VB,FB=M[L[b][0]]; Ra,ta=L[a][1:]; Rb,tb=L[b][1:]
                for q,w in h[:60]:
                    va,vb=[ta+Ra@V[i] for i in F[q]],[tb+Rb@VB[i] for i in FB[w]]
                    ca,cb=min(va,key=lambda v:min((v-u).length for u in vb)),min(vb,key=lambda v:min((v-u).length for u in va))
                    r[2].add((tuple(round(c,2) for c in ca),tuple(round(c,2) for c in cb)))
        for b in ('body','nose','cabin'):
            h=t[a].overlap(st[b])
            if h: r=tot.setdefault(a+'/'+b,[0,0,set(),None]); r[0]+=1; r[1]=max(r[1],len(h)); r[3]=r[3] or idx; V,F=M[L[a][0]]; r[2].update(tuple(round(c,2) for c in V[F[q][0]]) for q,_ in h[:40])
    for a in ks:
        mt=tree(L[a],True)
        for b in ('body','nose','cabin'):
            h=mt.overlap(st[b])
            if h: r=tot.setdefault('RIGHT '+a+'/'+b,[0,0,set(),None]); r[0]+=1; r[1]=max(r[1],len(h)); r[3]=r[3] or idx
    n+=1
N=Vector(P['nose'])
hs=[tree(q) for i in (0,8,20,30) for a,q in limb(i).items() if a[:3] in('fin','pal')]
for yaw in (0,):
    for pit in (0,):
        for roll in (0,):
            R=Matrix.Rotation(math.radians(yaw),3,'Z')@Matrix.Rotation(math.radians(pit),3,'Y')@Matrix.Rotation(math.radians(roll),3,'X')
            tn=T('nose',R,N); hit('nose',tn,'body',st['body'],(yaw,pit))
            for h in hs: hit('nose',tn,'handL',h,(yaw,pit))
hit('body',st['body'],'cabin',st['cabin'],'static')
for b in ('petal','hatch','rampwheelout'): hit(b,st[b],'body',st['body'],'rest')
for sd in 'LR':   # rear wheels: arm through its swing, wheel turning on it
    A,W0=Vector(P['swing'+sd]),Vector(P['roll'+sd])
    for an in (-10,-5,0,5,10,15,20):
        R=Matrix.Rotation(math.radians(an),3,'Y'); sw=T('swing'+sd,R,A); hit('swing'+sd,sw,'body',st['body'],an)
        for sp in range(0,36,6):
            w=T('roll'+sd,R@Matrix.Rotation(math.radians(sp),3,'Y'),W0,A+R@(W0-A)); hit('roll'+sd,w,'body',st['body'],an); hit('roll'+sd,w,'swing'+sd,sw,an)
# the feelers' own bending (sway in earthship_import.py), the nose itself still
V,F=M['nose']; N=Vector(P['nose'])
for tm in range(0,60,2):
    for curl in (0,.4,.75):
        out=[]
        for v in V:
            q=(v-N)*100; y,z=-q.y,q.z; r=math.hypot(y,z); a=math.atan2(z,y); i_=math.floor((a+3.14159)/6.28318*22)
            w=min(1,max(0,(r-26)/70))**2; fr=lambda x:x-math.floor(x)
            ph=fr(math.sin(i_*12.9898)*43758.5453)*6.28; sl=math.sin(tm*(1.1+.5*fr(i_*.37))+ph); qk=math.sin(tm*17+ph*3)
            ry,rz=y/max(r,1),z/max(r,1); tt=sl*9+qk*5; rr=math.sin(tm*.8+ph)*8-20*curl
            out.append(N+Vector(((q.x+(math.sin(tm*1.3+ph*2)*9+qk*4+16*curl)*w),-(y+(-rz*tt+ry*rr)*w),z+(ry*tt+rz*rr)*w))/100)
        hit('nose',BVHTree.FromPolygons(out,F),'body',st['body'],('feelers',tm))
print('POSES',n)
for k,(a,b,c,d) in tot.items(): print('HIT',k,'poses',a,'max pairs',b,'first',d,'at',sorted(c)[:14],len(c))
print('JOINT TOTAL',sum(v[1] for v in tot.values()))

import bpy
KEEP={}
for o in list(bpy.data.objects):
    if o.type=='MESH': o.hide_render=True
COL={'b':(.45,.43,.4,1),'n':(.6,.25,.2,1),'h':(.6,.48,.25,1),'s':(.3,.45,.55,1),'p':(.5,.42,.25,1),'f':(.35,.35,.37,1),'w':(.7,.7,.66,1),'r':(.2,.2,.2,1)}
def show(name,V,F,pz,flip=False):
    me=bpy.data.meshes.new(name); me.from_pydata([tuple(v) for v in V],[],[tuple(reversed(f)) for f in F] if flip else F)
    o=bpy.data.objects.new(name,me); bpy.context.scene.collection.objects.link(o); o.color=COL[name[0]]; o['pz']=pz; o['new']=1
for p in ('body','nose','swingL','rollL','swingR','rollR'): show(p,*M[p],0)
for pz,idx in ((0,200),(1,23),(3,8)):
    for a,(m_,R,at) in limb(idx).items():
        V,F=M[m_]; show(a,[at+R@v for v in V],F,10+pz)
s=bpy.context.scene; s.render.engine='BLENDER_WORKBENCH'; sh=s.display.shading; sh.light='STUDIO'; sh.color_type='OBJECT'; sh.show_cavity=True; sh.show_shadows=True
s.render.resolution_x,s.render.resolution_y=1300,850
c=bpy.data.objects.new('c',bpy.data.cameras.new('c')); s.collection.objects.link(c); s.camera=c; c.data.lens=40
c.data.lens=45
VIEWS=eval(os.environ.get('VIEWS','0')) or [('a',(7.6,7.2,4.0),(4.6,2.9,1.7),0),('b',(7.9,5.6,2.9),(5.1,3.0,1.8),0),('c',(4.3,1.9+4.6,3.6),(4.5,3.0,1.8),1),('d',(6.4,1.4,2.9),(5.0,3.0,1.9),0),('e',(8.0,4.2,0.9),(5.6,3.2,1.5),0),('f',(3.0,6.4,2.2),(3.8,2.6,1.9),3)]
for name,cam,tgt,pz in VIEWS:
    for o in s.objects:
        if 'new' in o: o.hide_render=not (o['pz']==0 or o['pz']==10+pz)
    c.location=cam; c.rotation_euler=(Vector(tgt)-Vector(cam)).to_track_quat('-Z','Y').to_euler()
    s.render.filepath=os.path.join(os.environ.get('TEMP','.'),'j_'+name+'.png'); bpy.ops.render.render(write_still=True)
