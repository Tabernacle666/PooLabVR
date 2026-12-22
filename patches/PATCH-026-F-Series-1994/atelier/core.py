"""Usinage en millimètres. Repère Blender X droite, Y avant, Z haut."""
import bpy, sys, json, math, os
from pathlib import Path
from mathutils import Vector as V, Matrix, Euler, Quaternion
from math import pi, sin, cos, atan2, radians as rad, sqrt, hypot
import numpy as np
from functools import lru_cache
args=sys.argv[sys.argv.index('--')+1:]
OUT=Path(args[0]).resolve()
OUT.mkdir(exist_ok=True,parents=True)
variant=args[1]
WB,AF,heavy={'F190':(4826,1905,False),'F256':(6502.4,3302,False),'FT154':(3911.6,1397,True)}[variant]
rear=-WB-AF
axles=[-WB+650.24,-WB-680.72] if heavy else [-WB]
radius=527 if heavy else 509.5
draft='--draft' in args
bpy.ops.wm.read_factory_settings(use_empty=True)
S=bpy.context.scene
S.unit_settings.system='METRIC'
S.render.engine='CYCLES'
S.render.fps=30
S.frame_start=1;S.frame_end=181
S.render.resolution_percentage=100
S.render.resolution_x=1440;S.render.resolution_y=960
S.cycles.samples=12;S.cycles.use_denoising=False
S.cycles.max_bounces=6;S.cycles.transparent_max_bounces=12
S.view_settings.view_transform='AgX'
S.view_settings.look='AgX - Medium High Contrast'
S.view_settings.exposure=-0.52
bpy.context.preferences.filepaths.save_version=0
ALL={};CACHE={};M={};P={};groups={};rest={};pivots={};anchors={};lamps={};fasteners={};stages={}
X=(1,0,0);Y=(0,1,0);Z=(0,0,1);O=(0,0,0)
tau=2*pi
def col(name):
    global group
    if name not in groups:
        group=bpy.data.collections.new(name)
        S.collection.children.link(group);groups[name]=group
    group=groups[name]
col('00 • Assemblage')
def linear(c):
    return tuple((v/12.92 if v<.04045 else ((v+.055)/1.055)**2.4) for v in [int(c[j:j+2],16)/255 for j in (0,2,4)])
def mat(key,c,metal=0.,rough=.4,coat=0.,alpha=1.,grain=None,lit=None):
    m=bpy.data.materials.new(key)
    m.use_nodes=True
    b=m.node_tree.nodes.get('Principled BSDF')
    rgb=linear(c)
    m.diffuse_color=(*rgb,alpha)
    b.inputs['Base Color'].default_value=(*rgb,1)
    b.inputs['Metallic'].default_value=metal
    b.inputs['Roughness'].default_value=rough
    b.inputs['Coat Weight'].default_value=coat
    b.inputs['Coat Roughness'].default_value=.21
    if alpha<1:
        b.inputs['Alpha'].default_value=alpha
        m.surface_render_method='BLENDED'
        b.inputs['IOR'].default_value=1.46
    if grain:
        nodes=m.node_tree.nodes;link=m.node_tree.links.new
        coords=nodes.new('ShaderNodeTexCoord');coords.location=(-1050,-100)
        n=nodes.new('ShaderNodeTexNoise');n.location=(-820,-100)
        n.inputs['Scale'].default_value=grain[0]
        n.inputs['Detail'].default_value=2.
        link(coords.outputs['Object'],n.inputs['Vector'])
        bump=nodes.new('ShaderNodeBump');bump.location=(-510,-280)
        bump.inputs['Strength'].default_value=.4;bump.inputs['Distance'].default_value=grain[1]
        link(n.outputs[0],bump.inputs['Height']);link(bump.outputs[0],b.inputs['Normal'])
        mp=nodes.new('ShaderNodeMapRange');mp.location=(-510,50)
        mp.inputs[3].default_value=max(0.,rough-.12);mp.inputs[4].default_value=rough+.12
        link(n.outputs[0],mp.inputs[0]);link(mp.outputs[0],b.inputs['Roughness'])
    if lit:
        lamps[key]=lit
        b.inputs['Emission Color'].default_value=(*linear(lit[1]),1)
        b.inputs['Emission Strength'].default_value=0
    M[key]=m
    P[key]=dict(baseColorFactor=[*rgb,alpha],metallicFactor=metal,roughnessFactor=rough)
for k,c,me,r in [
('zinc','b0aea1',.84,.35),('chrome','d6dce2',.95,.16),('nickel','959690',.82,.39),
('iron','555759',.71,.52),('oil','373330',.64,.45),('dark','23282a',.53,.45),
('rim','d5d4c9',.4,.34),('hub','3b4140',.52,.42),('spring','3c4040',.65,.5),
('brass','b18c51',.67,.38),('block','9d6340',.38,.52),('blue','0c3675',.32,.23),
('black','101314',.04,.52),('hose','252726',.02,.6),('rubber','262729',0,.72),
('white','edead9',0,.36),('ivory','d6c8aa',.04,.36),('tan','9c7557',0,.53),
('seam','754e37',0,.59),('pad','453934',0,.5),('plastic','373636',0,.51),
('red','ad221b',.15,.32),('amber','d2620a',.16,.34),('yellow','e6aa24',.18,.42),
('green','265a46',.1,.37),('orange','ff6c24',0,.43),('dial','15191a',.03,.47),
('belt','433a35',0,.78),('reflect','b5bdc1',.97,.055),('ford','082958',.12,.25)]:
    mat(k,c,me,r)
mat('fleet','eee9d8',.23,.29,.48,grain=(480,.000012))
mat('edge','c4bda9',.3,.37,.2)
mat('frame','30363a',.56,.46,.09,grain=(320,.000033))
mat('vinyl','ae8867',0,.47,.13,grain=(920,.00022))
mat('vinylTop','bc9673',0,.47,.10,grain=(980,.00025))
mat('dash','282727',0,.54,grain=(1120,.00014))
mat('tire','222426',0,.71,grain=(640,.000105))
mat('tread','313133',0,.8,grain=(580,.00016))
mat('raised','2c2d2f',0,.63,grain=(750,.00008))
mat('window','86a9af',.16,.095,.36,.135)
mat('gaugeGlass','a7c1bf',.24,.12,.1,.065)
mat('headGlass','e5eff0',.34,.19,.32,.42,lit=('head','fff0c7',3.5))
mat('marker','ec760e',.14,.23,.55,.9,lit=('park','ff7107',3.4))
mat('signal','ea6508',.14,.21,.52,.9,lit=('signal','ff6a0a',4))
mat('tail','a91113',.16,.21,.56,.9,lit=('park','ff1603',2.2))
mat('stop','9d120d',.1,.24,.48,.92,lit=('brake','fa1e0b',4))
mat('reverse','ced5d6',.1,.22,.3,.8,lit=('reverse','fff4df',3))
mat('legend','efeedd',0,.43,lit=('panel','9dffb2',1.65))
mat('pointer','fa5b1e',0,.41,lit=('panel','ff4d0e',2.0))
mat('high','193763',.08,.25,.25,lit=('high','2882ff',3))
mat('pilot','174530',.08,.26,.2,lit=('signal','33ff70',2))
mat('alarm','701f19',.08,.27,.2,lit=('warning','ff1c0b',3.2))
def quat(rot):
    if isinstance(rot,Quaternion):return rot
    return Euler(tuple(rot),'XYZ').to_quaternion()
def place(name,mesh,p,par,rot=O,scale=(1,1,1)):
    o=bpy.data.objects.new(name,mesh);group.objects.link(o)
    if par is not None:o.parent=par
    o.location=(V(p)-rest.get(par,V(O)))*.001
    o.rotation_mode='QUATERNION';o.rotation_quaternion=quat(rot);o.scale=scale
    if mesh is None:
        rest[o]=V(p);o.empty_display_size=.014;o.empty_display_type='PLAIN_AXES'
    ALL[o.name]=o
    return o
root=place('FORD_'+variant,None,O,None)
def joint(name,p,par=root,role='pivot'):
    if name in ALL:raise ValueError(name)
    o=place(name,None,p,par)
    o['role']=role
    pivots[name]={'parent':par.name,'mm':list(p),'role':role}
    return o
def socket(name,p,kind,par=root,normal=Z):
    o=joint(name,p,par,'socket')
    o.empty_display_type='ARROWS';o.empty_display_size=.035
    o['interface']=kind;o['normal']=list(normal)
    anchors[name]={'interface':kind,'normal':list(normal)}
    return o
def data(name,verts,faces,m,smooth=True,fix=True):
    me=bpy.data.meshes.new(name)
    me.from_pydata([tuple(v*.001 for v in p) for p in verts],[],faces)
    if fix:
        import bmesh
        bm=bmesh.new();bm.from_mesh(me)
        bmesh.ops.recalc_face_normals(bm,faces=bm.faces[:])
        bm.to_mesh(me);bm.free()
    me.materials.append(M[m])
    if smooth:me.polygons.foreach_set('use_smooth',np.ones(len(me.polygons),dtype=np.bool_))
    me.update()
    return me
def model(n,v,f,m,par=root,smooth=True,fix=True):
    return place(n,data(n,v,f,m,smooth,fix),O,par)
def bridge(rings,loop=False,caps=True):
    L=len(rings);N=len(rings[0])
    assert all(len(i)==N for i in rings)
    F=[(i*N+j,i*N+(j+1)%N,(i+1)%L*N+(j+1)%N,(i+1)%L*N+j)
       for i in range(L if loop else L-1) for j in range(N)]
    if caps and not loop:F.extend([tuple(reversed(range(N))),tuple(range((L-1)*N,L*N))])
    return [p for ring in rings for p in ring],F
def fillet(me,r,segs,limit=.52):
    if r<=0:return
    import bmesh
    bm=bmesh.new();bm.from_mesh(me)
    edges=[e for e in bm.edges if e.is_manifold and e.calc_face_angle(0)>limit]
    bmesh.ops.bevel(bm,geom=edges,offset=r*.001,segments=2 if draft else segs,profile=.5,affect='EDGES',clamp_overlap=True)
    for f in bm.faces:f.smooth=not (len(f.verts)>4 or f.calc_area()>r*r*.000001*1.2)
    bm.to_mesh(me);bm.free();me.update()
def box(n,p,d,m,par=root,r=0,rot=O,seg=5):
    key=('block',tuple(d),m,r,seg)
    if key not in CACHE:
        a,b,c=[x*.5 for x in d]
        assert min(a,b,c)>0,(n,d)
        v,f=bridge([[(x,y,z) for x,y in [(-a,-b),(a,-b),(a,b),(-a,b)]] for z in [-c,c]])
        me=data(n,v,f,m,False,False);fillet(me,min(r,.999*min(a,b,c)),seg)
        CACHE[key]=me
    return place(n,CACHE[key],p,par,rot)
def rr(w,h,r,N=8):
    r=min(r,w*.49999,h*.49999)
    return [(sx*(w*.5-r)+r*cos((k+j/N)*pi/2),sy*(h*.5-r)+r*sin((k+j/N)*pi/2))
            for k,(sx,sy) in enumerate([(1,1),(-1,1),(-1,-1),(1,-1)]) for j in range(N+1)]
def orient(axis):
    return V(Z).rotation_difference(V(axis).normalized())
def latheMesh(n,profile,m,N=64,loop=False,smooth=True):
    N=max(12,N//3) if draft and N>20 else N
    key=('turn',tuple(map(tuple,profile)),m,N,loop,smooth)
    if key not in CACHE:
        rings=[[(r*cos(i*tau/N),r*sin(i*tau/N),z) for i in range(N)] for z,r in profile]
        v,f=bridge(rings,loop)
        me=data(n,v,f,m,smooth,False)
        if not loop:
            me.polygons[-2].use_smooth=False;me.polygons[-1].use_smooth=False
        CACHE[key]=me
    return CACHE[key]
def lathe(n,p,profile,m,par=root,axis=Z,N=64,loop=False,smooth=True):
    return place(n,latheMesh(n,profile,m,N,loop,smooth),p,par,orient(axis))
def cyl(n,p,r,L,m,par=root,axis=Z,N=48,b=.0):
    h=L*.5;b=min(b,r*.49,h*.9)
    prof=[(-h,r),(h,r)] if not b else [(-h,r-b),(-h+.293*b,r-.293*b),(-h+b,r),(h-b,r),(h-.293*b,r-.293*b),(h,r-b)]
    return lathe(n,p,prof,m,par,axis,N,False,N>10)
def ring(n,p,r,inner,L,m,par=root,axis=Z,N=64,b=0.):
    h=L*.5;b=min(b,h*.88,(r-inner)*.42)
    prof=[(-h,r),(h,r),(h,inner),(-h,inner)] if not b else [(-h,r-b),(-h+b,r),(h-b,r),(h,r-b),(h,inner+b),(h-b,inner),(-h+b,inner),(-h,inner+b)]
    return lathe(n,p,prof,m,par,axis,N,True,N>10)
def between(n,a,b,r,m,par=root,N=32,edge=0):
    a,b=V(a),V(b)
    return cyl(n,(a+b)/2,r,(b-a).length,m,par,b-a,N,edge)
def poly(n,path,lo,hi,axis,m,par=root,r=0,seg=4):
    v,f=bridge([[tuple([a,b][:axis]+[d]+[a,b][axis:]) for a,b in path] for d in [lo,hi]])
    o=model(n,v,f,m,par,False);fillet(o.data,r,seg);return o
def cat(points,n=5,closed=False):
    a=list(map(V,points));L=len(a)
    A=([a[-1]]+a+a[:2]) if closed else ([a[0]]+a+[a[-1]])
    def eval4(p,q,r,s,t):
        return q+(r-p)*(.5*t)+(2*p-5*q+4*r-s)*(.5*t*t)+(-p+3*q-3*r+s)*(.5*t*t*t)
    return [eval4(*A[i:i+4],j/n) for i in range(L if closed else L-1) for j in range(n)]+([] if closed else [a[-1]])
def tube(n,points,r,m,par=root,sub=0,loop=False,N=16):
    pts=cat(points,sub,loop) if sub else list(map(V,points))
    N=min(8,N) if draft else N
    rings=[];u=None
    for i,p in enumerate(pts):
        a=pts[i-1] if loop or i else p
        b=pts[(i+1)%len(pts)] if loop or i+1<len(pts) else p
        w=(b-a).normalized()
        if u is None:u=w.orthogonal().normalized()
        v=w.cross(u).normalized();u=v.cross(w).normalized()
        rings.append([p+r*(cos(t*tau/N)*u+sin(t*tau/N)*v) for t in range(N)])
    verts,faces=bridge(rings,loop)
    return model(n,verts,faces,m,par,True,False)
def ell(n,p,d,m,par=root,rot=O,N=48):
    K=max(10,N//2)
    prof=[(sin(t*pi/K),cos(t*pi/K)) for t in range(-K//2+1,K//2)]
    return place(n,latheMesh(n,prof,m,N),p,par,rot,tuple(k*.5 for k in d))
def bolt(n,p,r,axis,par=root,m='zinc',thread=False):
    """Face d'appui à p. Empreinte hexagonale, embase et rondelle indépendantes."""
    w=V(axis).normalized();p=V(p)
    cyl(n+'.washer',p+w*r*.125,r*1.34,r*.25,m,par,w,48,r*.06)
    o=lathe(n,p,[(.25*r,.91*r),(.33*r,r),(.97*r,r),(1.06*r,.87*r)],m,par,w,6,False,False)
    if thread:
        cyl(n+'.stem',p+1.08*r*w,.57*r,.58*r,'iron',par,w,40,.06*r)
        for j in range(3):ring(n+'.thread',p+w*r*(1.1+.09*j),.61*r,.54*r,.055*r,m,par,w,48,.02*r)
    return o
def removable(n,p,axis,par,part,r=9,L=40):
    j=joint(n,p,par,'screw')
    w=V(axis).normalized()
    bolt(n+'.hex',p,r,w,j)
    cyl(n+'.shaft',V(p)-w*(L/2),r*.56,L,'iron',j,axis,40,.35)
    h=r*.19
    path=[(r*.57*cos(i*tau/16),r*.57*sin(i*tau/16),-L+1+h*i/16) for i in range(int((L-3)/h*16)+1)]
    if not draft:place(n+'.helix',helixData(n,r,L,path),p,j,orient(axis))
    fasteners[n]=dict(axis=list(axis),pitch=h,travel=L+3,part=part)
    return j
def helixData(n,r,L,path):
    key=('helix',r,L)
    if key not in CACHE:
        rings=[]
        for i,(x,y,z) in enumerate(path):
            rings.append([(x+dr*r*cos(i*tau/16),y+dr*r*sin(i*tau/16),z+r*dz) for dr,dz in [(-.03,-.081),(.048,-.013),(.048,.013),(-.03,.081)]])
        v,f=bridge(rings);CACHE[key]=data(n,v,f,'zinc',True,True)
    return CACHE[key]
def font(n,txt,p,size,m,par=root,rot=(pi/2,0,0),depth=.24,b=.04):
    key=('font',txt,size,m,depth,b)
    if key not in CACHE:
        cu=bpy.data.curves.new(n,'FONT');cu.body=txt;cu.align_x='CENTER';cu.align_y='CENTER'
        cu.size=size*.001;cu.extrude=depth*.001;cu.bevel_depth=b*.001;cu.bevel_resolution=2;cu.resolution_u=8
        cu.materials.append(M[m]);CACHE[key]=cu
    return place(n,CACHE[key],p,par,rot)
def rotkey(o,frame,axis,a):
    q=Quaternion(axis,a)
    if o.rotation_quaternion.dot(q)<0:q.negate()
    o.rotation_quaternion=q;o.keyframe_insert('rotation_quaternion',frame=frame)
def movkey(o,frame,offset):
    o.location=(rest[o]-rest.get(o.parent,V(O))+V(offset))*.001;o.keyframe_insert('location',frame=frame)
for side in ['L','R']:
    mat('signal'+side,'ea6508',.14,.21,.52,.9,lit=('turn'+side,'ff6a0a',4))
    mat('pilot'+side,'174530',.08,.26,.2,lit=('turn'+side,'33ff70',2))
    mat('stop'+side,'9d120d',.1,.24,.48,.92,lit=('stop'+side,'fa1e0b',4))
for warning in ['Oil','Air']:
    mat('alarm'+warning,'701f19',.08,.27,.2,lit=('alarm'+warning,'ff1c0b',3.2))
