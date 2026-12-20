"""From repository root: blender -b --python-exit-code 1 -P tools/gt94/export.py"""
import bpy as b, sys, math, struct, json, tempfile, runpy, zipfile
from pathlib import Path
from mathutils import Vector, Matrix
from collections import defaultdict

# Group by actual mechanical pivot, then by material. +Y,+Z,+X in Blender
# become right, up, rear in the glTF. Index buffers stay local to each mesh.
groups=defaultdict(dict)
pivots={}
materials={}
def put(group,material,pivot,vs,fs,normals=()):
    pivots[group]=pivot
    verts,indices,ns=groups[group].setdefault(material,([],[],[]))
    ns.extend((y,z,x) for x,y,z in normals)
    base=len(verts)
    verts.extend((y-pivot[0],z-pivot[1],x-pivot[2]) for x,y,z in vs)
    indices.extend(base+i for f in fs for i in f)
def material(a):
    name=a.name
    p=a.node_tree.nodes['Principled BSDF'].inputs
    alpha={'Fume':.115,'Vitres mobiles':.13,'Toit fume':.33}.get(name,1.)
    color=list(a.diffuse_color[:3])+[alpha]
    data=dict(name=name,doubleSided=True,pbrMetallicRoughness=dict(baseColorFactor=color,
              metallicFactor=p['Metallic'].default_value,roughnessFactor=p['Roughness'].default_value))
    if alpha!=1:data['alphaMode']='BLEND'
    if name=='Phosphore':data['emissiveFactor']=[1,.33,.042]
    if name=='Rubis':data['emissiveFactor']=[.32,.003,.001]
    materials[name]=data
    return name
wparts='Pneu Jante Bord Disque Piste Moyeu Branche Ecrou Crampon Bande'.split()
zero=(0.,0.,0.)
def collect(rally):
    graph=b.context.evaluated_depsgraph_get()
    for obj in b.context.scene.objects:
        name=obj.name.split('.')[0]
        if obj.type not in ('MESH','CURVE','FONT') or obj.hide_render or name=='Cyclorama':continue
        wheel=name in wparts
        if rally and not wheel:continue
        if name=='Crampon':obj.modifiers.clear()
        if name in ('Branche','Ecrou'):
            for mod in obj.modifiers:mod.segments=1
        ev=obj.evaluated_get(graph)
        me=ev.to_mesh()
        me.transform(ev.matrix_world)
        me.calc_loop_triangles()
        group='BODY'
        pivot=zero
        if wheel:
            center=sum((v.co for v in me.vertices),Vector())/len(me.vertices)
            rear=center.x>0
            sign=1 if center.y>0 else -1
            group=('RALLY' if rally else 'GT')+('R' if rear else 'F')+('R' if sign>0 else 'L')
            width=(.275 if rear else .225) if rally else (.315 if rear else .245)
            pivot=(sign*((.966 if rear else .915)-width/2),.326,1.24 if rear else -1.24)
        elif name in ['Volant','Klaxon']:
            group='STEERING'
            pivot=(-.385,.634,-.061)
        elif name in ['side','t-top']:group=name
        elif name in ['Phare escamotable','Phare','Optique']:
            group='LIDS' if name=='Phare escamotable' else 'BULBS'
            pivot=(0,.628,-1.768)
        elif name in ('SUNNY','AUTO','LIVE','WINDOWS','RESCUE','LIGHTS','WHEELS'):group='CRT'
        bymat=defaultdict(list)
        # Split only along Blender corner normals, including the bevels.
        # Keep the original triangles and pivots in both wheel sets.
        corners=me.corner_normals
        for tri in me.loop_triangles:
            if tri.area>1e-12:
                bymat[tri.material_index].append([(v,corners[l].vector[:]) for v,l in zip(tri.vertices,tri.loops)])
        for k,faces in bymat.items():
            m=material(me.materials[k])
            ids=sorted({i for f in faces for i in f})
            lookup={idx:i for i,idx in enumerate(ids)}
            put(group,m,pivot,[me.vertices[i].co[:] for i,n in ids],
                [[lookup[i] for i in f] for f in faces],[n for i,n in ids])
        ev.to_mesh_clear()
def panel(g,x,y,z,w,h):
    put(g,'Phosphore',zero,[(x,y+u*w/2,z+v*h/2) for u,v in [(-1,-1),(1,-1),(1,1),(-1,1)]],[(0,1,2),(0,2,3)])
def text(g,label,x,y,z,size):
    c=b.data.curves.new(g,'FONT')
    c.body=label;c.size=size;c.align_x='CENTER';c.align_y='CENTER'
    ob=b.data.objects.new(g,c)
    b.context.scene.collection.objects.link(ob)
    ob.rotation_euler=(math.pi/2,0,math.pi/2)
    ob.location=(x,y,z)
    ev=ob.evaluated_get(b.context.evaluated_depsgraph_get())
    me=ev.to_mesh()
    me.transform(ev.matrix_world)
    me.calc_loop_triangles()
    put(g,'Phosphore',zero,[v.co[:] for v in me.vertices],[f.vertices[:] for f in me.loop_triangles if f.area>1e-12])
    ev.to_mesh_clear()
    b.data.objects.remove(ob,do_unlink=True)
def dashboard():
    names=[['SUN','RAIN','SNOW','HELL'],['OFF','100','400','800'],['LIVE','PAUSE','DAY','NIGHT','BLACK'],['SOS'],
           ['OFF','DASH','LOW','HIGH'],['GT','RALLY'],['NONE','SIDE','T-TOP','ALL']]
    for tile,cell in enumerate([0,1,2,4,5,6,3]):
        y=.068+(cell%4-1.5)*.062
        z=.628+(.5-cell//4)*.078
        for j,value in enumerate(names[tile]):text('T%d%d'%(tile,j),value,-.249,y,z-.029,.013)
    panel('CURSOR',-.248,0,0,.05,.0026)
    text('CRT','A',-.249,.161,.583,.026)
    # 3 speed, 4 distance, 3 hours and 2 minutes.
    for i in range(12):
        y,z,w=((- .603+i*.049,.698,.034) if i<3 else
               (-.41+(i-3)*.026,.718,.017) if i<7 else
               (-.41+(i-7)*.026+(.009 if i>=10 else 0),.655,.017))
        for j,(u,v) in enumerate([(0,1),(.5,.5),(.5,-.5),(0,-1),(-.5,-.5),(-.5,.5),(0,0)]):
            panel('D%02d%d'%(i,j),-.295,y+u*w,z+v*w,w*(.92 if u==0 else .14),w*(.14 if u==0 else .91))
    text('CLUSTER','KM/H',-.295,-.453,.697,.02)
    text('CLUSTER','KM',-.295,-.285,.719,.016)
    text('CLUSTER',':',-.295,-.34,.656,.023)
    panel('RPM',-.295,0,.636,.17,.009)
    for i in range(16):panel('MAP'+str(i),-.295,0,0,.005,.005)
def export():
    buf=bytearray()
    doc=dict(asset=dict(version='2.0'),scene=0,scenes=[dict(nodes=[0])],nodes=[dict(name='GT94_ROOT',children=[])],
             meshes=[],materials=list(materials.values()),bufferViews=[],accessors=[])
    def accessor(values,pos):
        view=dict(buffer=0,byteOffset=len(buf))
        if pos:
            for p in values:buf.extend(struct.pack('<fff',*p))
        else:buf.extend(struct.pack('<%dI'%len(values),*values))
        view['byteLength']=len(buf)-view['byteOffset']
        a=dict(bufferView=len(doc['bufferViews']),count=len(values),componentType=5126 if pos else 5125,type='VEC3' if pos else 'SCALAR')
        if pos:a.update(min=list(map(min,zip(*values))),max=list(map(max,zip(*values))))
        doc['bufferViews'].append(view);doc['accessors'].append(a)
        return len(doc['accessors'])-1
    for g,parts in groups.items():
        prim=[]
        for mat,(vs,fs,ns) in parts.items():
            assert len(fs)>0 and max(fs)<len(vs)
            attributes=dict(POSITION=accessor(vs,True))
            if ns and mat!="Phosphore":
                assert len(ns)==len(vs)
                attributes['NORMAL']=accessor(ns,True)
            prim.append(dict(attributes=attributes,indices=accessor(fs,False),material=list(materials).index(mat)))
        doc['nodes'][0]['children'].append(len(doc['nodes']))
        doc['nodes'].append(dict(name=g,mesh=len(doc['meshes']),translation=pivots[g]))
        doc['meshes'].append(dict(name=g,primitives=prim))
    doc['buffers']=[dict(byteLength=len(buf))]
    raw=json.dumps(doc,separators=(',',':')).encode()
    raw+=b' '*(-len(raw)%4)
    glb=struct.pack('<4sIII4s',b'glTF',2,28+len(raw)+len(buf),len(raw),b'JSON')+raw+struct.pack('<I4s',len(buf),b'BIN\0')+buf
    with zipfile.ZipFile('patches/GT94.zip','w') as archive:
        archive.writestr(zipfile.ZipInfo('GT94.glb'),glb,compress_type=zipfile.ZIP_DEFLATED,compresslevel=9)
    print('GT94',len(groups),len(glb))
with tempfile.TemporaryDirectory() as temp:
    for rally in [False,True]:
        sys.argv=['blender','--',str(Path(temp)/'car.blend'),'up']+(['rally'] if rally else [])
        runpy.run_path(str(Path(__file__).with_name('maquette.py')))
        collect(rally)
        if not rally:dashboard()
export()
