"""blender -b -t 4 --python-exit-code 1 -P tools/urban1994.py
Axes Blender X,Y,Z = droite, route, hauteur. L'import OASIS donne X,Z,Y.
"""
import bpy, json, struct, zlib, tempfile
from mathutils import Vector
from math import pi, cos, sin, tau
from pathlib import Path
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT/'assets/urban1994'
OUT.mkdir(exist_ok=True, parents=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system='METRIC'
palette = {}
sources = {}
def material(name, rgb, physical, metallic=0., rough=.65):
    m=bpy.data.materials.new(name)
    m.use_nodes=True
    p=m.node_tree.nodes.get('Principled BSDF')
    p.inputs['Base Color'].default_value=(*rgb,1)
    p.inputs['Roughness'].default_value=rough
    p.inputs['Metallic'].default_value=metallic
    m.diffuse_color=(*rgb,1)
    palette[name]=physical
    return m

zinc=material('Zinc patine',(.33,.35,.36),'metal.steel_galvanized',.78,.48)
iron=material('Fonte',(.056,.047,.04),'metal.steel_raw',.65)
alu=material('Aluminium coule',(.44,.46,.43),'metal.aluminum_raw',.7,.42)
rubber=material('Gaine',(.017,.016,.015),'polymer.insulated_cable')
wire=material('Conducteur',(.25,.25,.23),'metal.aluminum_raw',.65)
porc=material('Porcelaine brune',(.104,.039,.019),'ceramic.porcelain_glazed',0,.18)
paint=material('Cuve grise',(.335,.385,.357),'metal.steel_painted',.22,.48)
sodium=material('SHP refracteur',(.79,.69,.5),'electronic.emissive_diffuser',0,.28)
bulb=sodium.node_tree.nodes.get('Principled BSDF')
bulb.inputs['Emission Color'].default_value=(1,.41,.08,1)
bulb.inputs['Emission Strength'].default_value=3
timber=material('Traverse',(.235,.16,.097),'wood.solid_raw')
wood=material('Fut fendille', (1,1,1),'wood.solid_raw',0,.9)
copper=material('Terre',(.133,.128,.083),'metal.copper_oxidized',.5)
# Seamless circumferential grain, local knot distortions and tapering checks.
# Red channel of the linear auxiliary image stores height, white at peaks.
def png(data):
    def chunk(t,b):
        return struct.pack('>I',len(b))+t+b+struct.pack('>I',zlib.crc32(t+b))
    h,w,_=data.shape
    rows=b''.join(b'\0'+r.tobytes() for r in data[::-1])
    return b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',w,h,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(rows,9))+chunk(b'IEND',b'')

def grain():
    w,h=512,2048
    rng=np.random.default_rng(1979)
    y,x=np.mgrid[:h,:w].astype('f')
    def noise(cols,rows):
        a=rng.normal(size=(rows,cols)).astype('f')
        u=x*(cols/w)
        v=y*(rows/h)
        i,j=u.astype(int),v.astype(int)
        u-=i;v-=j
        u=u*u*(3-2*u);v=v*v*(3-2*v)
        def row(j):
            return a[j,i]*(1-u)+a[j,(i+1)%cols]*u
        return (row(j)*(1-v)+row((j+1)%rows)*v).astype('f')
    warp=2*noise(10,6)+.52*noise(27,30)
    knots=0
    for cx,cy in [(102,235),(421,702),(194,1537),(58,1208),(329,1830),(305,946)]:
        dx=x-cx;dy=(y-cy)*.56
        r=np.hypot(dx,dy)
        warp-=dx*.92*np.exp(-r*r/680)
        knots+=np.exp(-r*r/130)*(1+.35*np.cos(r*1.4))
    tint=noise(16,4)
    fiber=noise(340,14)*.65+noise(195,36)*.36+noise(94,9)*.65
    fiber=np.take_along_axis(fiber,np.rint(x+warp).astype(int)%w,axis=1)
    shakes=np.zeros_like(x)
    for _ in range(80):
        cx,cy=rng.uniform(0,w),rng.uniform(0,h)
        dy=(y[:,0]-cy+h/2)%h-h/2
        width=rng.uniform(.4,2.5)*np.maximum(.01,1-abs(dy)/rng.uniform(52,360))
        drift=np.sin(dy*.04)*.65+np.sin(dy*.13)*.27+np.sin(tau*dy/h*5)*2
        dx=abs((x+warp-cx+drift[:,None]+w/2)%w-w/2)
        shakes=np.maximum(shakes,np.exp(-(dx/width[:,None])**2)*np.minimum(1,width[:,None]*1.8))
    grain=fiber*10+tint*12+noise(64,4)*7+noise(450,1160)*3
    sun=np.clip(.48+.25*noise(11,4)+.14*tint,0,1)
    color=np.array([115,83,57])+sun[:,:,None]*[35,48,59]+(grain-64*shakes-33*knots)[:,:,None]
    height=np.clip(.84+.0037*grain-.74*shakes-.17*knots,0,1)
    nx=(np.roll(height,1,1)-np.roll(height,-1,1))*2.15
    ny=(np.roll(height,1,0)-np.roll(height,-1,0))*2.15
    normal=np.stack([nx,ny,np.ones_like(nx)],-1)
    normal=127.5*(1+normal/np.linalg.norm(normal,axis=2)[:,:,None])
    linear=np.stack([height*255,np.full_like(x,245),np.zeros_like(x)],-1)
    return [png(np.clip(d,0,255).astype('uint8')) for d in (color,normal,linear)]
if __name__ == "__main__":
    maps=grain()
    with tempfile.TemporaryDirectory() as temp:
        tree=wood.node_tree
        bsdf=tree.nodes.get('Principled BSDF')
        for n,(name,data) in enumerate(zip(['Cernes','Normales','Hauteur'],maps)):
            path=Path(temp)/(name+'.png')
            path.write_bytes(data)
            tex=tree.nodes.new('ShaderNodeTexImage')
            tex.location=(-820,300-n*320)
            tex.image=bpy.data.images.load(str(path))
            tex.image.pack()
            tex.image.filepath='//'+path.name
            if n: tex.image.colorspace_settings.name='Non-Color'
            if n==0: tree.links.new(tex.outputs[0],bsdf.inputs['Base Color'])
            if n==1:
                node=tree.nodes.new('ShaderNodeNormalMap')
                node.location=(-340,-80)
                tree.links.new(tex.outputs[0],node.inputs['Color'])
                tree.links.new(node.outputs[0],bsdf.inputs['Normal'])
            if n==2:
                tex.label='OASIS SPOM 8 mm (R)'
                split=tree.nodes.new('ShaderNodeSeparateColor')
                split.location=(-410,-390)
                tree.links.new(tex.outputs[0],split.inputs[0])
                tree.links.new(split.outputs[1],bsdf.inputs['Roughness'])

def begin(name):
    global coll
    coll=bpy.data.collections.new(name)
    scene.collection.children.link(coll)
    bpy.ops.object.select_all(action='DESELECT')

def mesh(name,m,v,f,smooth=False):
    data=bpy.data.meshes.new(name)
    data.from_pydata(v,[],f)
    data.update()
    ob=bpy.data.objects.new(name,data)
    coll.objects.link(ob)
    ob.data.materials.append(m)
    if smooth:
        for p in data.polygons:p.use_smooth=len(p.vertices)==4
    return ob

def box(name,m,c,size):
    v=[(c[0]+a*size[0]/2,c[1]+b*size[1]/2,c[2]+d*size[2]/2)
       for d in [-1,1] for a,b in [(-1,-1),(1,-1),(1,1),(-1,1)]]
    return mesh(name,m,v,[(3,2,1,0),(4,5,6,7)]+[(i,(i+1)%4,4+(i+1)%4,4+i) for i in range(4)])

def rings(name,m,loops,smooth=True):
    n=len(loops[0])
    faces=[(j+i,j+(i+1)%n,j+n+(i+1)%n,j+n+i) for j in range(0,(len(loops)-1)*n,n) for i in range(n)]
    return mesh(name,m,sum(loops,[]),faces+[tuple(reversed(range(n))),tuple(range((len(loops)-1)*n,len(loops)*n))],smooth)

def lathe(name,m,x,y,profile,n=20,smooth=True):
    return rings(name,m,[[(x+r*cos(tau*i/n),y+r*sin(tau*i/n),z) for i in range(n)] for z,r in profile],smooth)

def pipe(name,m,points,r,n=10):
    p=list(map(Vector,points))
    loops=[]
    tangent=(p[1]-p[0]).normalized()
    a=tangent.orthogonal().normalized()
    for i,point in enumerate(p):
        t=(p[min(i+1,len(p)-1)]-p[max(i-1,0)]).normalized()
        b=t.cross(a).normalized()
        a=b.cross(t).normalized()
        loops.append([point+r*(cos(tau*j/n)*a+sin(tau*j/n)*b) for j in range(n)])
    return rings(name,m,loops)

def rod(name,m,a,b,r,n=10):return pipe(name,m,[a,b],r,n)
def insulator(x,y,z):
    profile=[(0,.036)]
    for i in range(3):
        h=.04*i
        profile.extend([(h+.004,.08-i*.01),(h+.015,.08-i*.01),(h+.034,.039)])
    profile.extend([(.132,.048),(.144,.036),(.157,.047),(.173,.034)])
    lathe('Isolateur à jupes',porc,x,y,[(z+h,r) for h,r in profile],16)

# Merge by material only for the runtime copy. Keep every fitting editable.
def export(name,offset=(0,0,0)):
    slots={}
    for o in list(coll.objects):
        slots.setdefault(o.data.materials[0],[]).append(o)
    tmp=[]
    for mat,objects in slots.items():
        bpy.ops.object.select_all(action='DESELECT')
        for ob in objects:
            copy=ob.copy()
            copy.data=ob.data.copy()
            scene.collection.objects.link(copy)
            copy.select_set(True)
        bpy.context.view_layer.objects.active=copy
        if len(objects)>1:bpy.ops.object.join()
        if mat==wood:
            # Triangulate end caps so tangent export works with the cylindrical UV seam.
            modifier=copy.modifiers.new('Tangentes','TRIANGULATE')
            modifier.min_vertices=5
            bpy.ops.object.modifier_apply(modifier=modifier.name)
        copy.name=mat.name
        tmp.append(copy)
    bpy.ops.object.select_all(action='DESELECT')
    for ob in tmp:ob.select_set(True)
    path=OUT/(name+'.glb')
    bpy.ops.export_scene.gltf(filepath=str(path),export_format='GLB',use_selection=True,
                              export_materials='EXPORT',export_tangents=True,export_image_format='AUTO',export_yup=True)
    for ob in tmp:bpy.data.objects.remove(ob,do_unlink=True)
    # The glTF exporter reconstructs roughness G. Restore our packed height R.
    raw=path.read_bytes()
    size=struct.unpack_from('<I',raw,12)[0]
    doc=json.loads(raw[20:20+size])
    if wood in slots:
        binary=bytearray(raw[28+size:])
        slot=next(m for m in doc['materials'] if m['name']==wood.name)
        pbr=slot['pbrMetallicRoughness']
        index=pbr['metallicRoughnessTexture']['index']
        view=doc['bufferViews'][doc['images'][doc['textures'][index]['source']]['bufferView']]
        view.update(byteOffset=len(binary),byteLength=len(maps[2]))
        binary+=maps[2]
        binary+=b'\0'*(-len(binary)%4)
        doc['buffers'][0]['byteLength']=len(binary)
        header=json.dumps(doc,separators=(',',':')).encode()
        header+=b' '*(-len(header)%4)
        path.write_bytes(struct.pack('<4sIII4s',b'glTF',2,28+len(header)+len(binary),len(header),b'JSON')+
                         header+struct.pack('<I4s',len(binary),b'BIN\0')+binary)
    sources[path.name]={'slots':{m['name']:palette[m['name']] for m in doc['materials']}}
    for ob in coll.objects:ob.location+=Vector(offset)

if __name__ == "__main__":
    begin('01 | Distribution sur bois')
    n=40
    fut=lathe('Bois traité',wood,0,0,[(-.09,.188),(.10,.18),(.9,.168),(2.7,.154),(6,.138),(9.91,.117),(9.96,.11)],n)
    uv=fut.data.uv_layers.new()
    for poly in fut.data.polygons:
        for k,j in enumerate(poly.loop_indices):
            v=fut.data.vertices[fut.data.loops[j].vertex_index].co
            uv.data[j].uv=((poly.index%n+(k in [1,2]))/n,v.z/4.08) if len(poly.vertices)==4 else (.5+v.x,.5+v.y)
    box('Traverse bois',timber,(0,-.175,9.63),(2.58,.113,.153))
    for h in [9.03,9.63]:
        rod('Boulon traversant',zinc,(0,-.278 if h>9.5 else -.18,h),(0,.165,h),.014)
        rod('Écrou hexagonal',iron,(0,.117,h),(0,.15,h),.026,6)
        box('Rondelle carrée',zinc,(0,.121,h),(.081,.008,.081))
    for sign in (-1,1):
        rod('Jambe de force',zinc,(0,-.115,9.03),(sign*.85,-.185,9.62),.021)
        rod('Boulon',zinc,(sign*.85,-.26,9.62),(sign*.85,-.095,9.62),.018,6)
    for x,h in [(-1.12,9.96),(0,10.28),(1.12,9.96)]:
        rod('Broche',zinc,(x,-.175,9.65),(x,-.175,h-.1),.025)
        insulator(x,-.175,h-.16)
        for s in (-1,1):
            rod('Ligature',wire,(x,-.175,h-.032),(x,s*.15-.175,h),.006,6)
    for x,z,r in [(.237,7.73,.023),(-.216,6.18,.019),(.204,5.72,.012)]:
        rod('Ferrure',zinc,(0,0,z),(x,0,z),.026)
        rod('Manchon',rubber,(x,-.084,z),(x,.084,z),r+.017)
    rod('Descente de terre',copper,(.05,.165,.01),(.05,.103,9.64),.004,8)
    for h in [.39,1.18,1.95,3.8,5.3,7.2,8.85]:
        y=.165-h*.0064
        pipe('Agrafe',zinc,[(.04,y-.03,h),(.04,y+.006,h),(.06,y+.006,h),(.06,y-.03,h)],.003,6)
    box('Plaquette inventaire',zinc,(.161,0,1.62),(.012,.086,.14))
    for z in [1.565,1.675]:rod('Clou',iron,(.157,0,z),(.174,0,z),.006)
    # Year stamp 78 in black enamel on the inspection tag.
    for offset,segments in [(-.016,'abc'),(.016,'abcdefg')]:
        for letter,y,z,w,h in [('a',0,.024,.024,.004),('b',.012,.012,.004,.024),
                               ('c',.012,-.012,.004,.024),('d',0,-.024,.024,.004),
                               ('e',-.012,-.012,.004,.024),('f',-.012,.012,.004,.024),('g',0,0,.024,.004)]:
            if letter in segments:box('Millésime',iron,(.1675,offset+y,1.62+z),(.002,w,h))
    for k in range(7):box('Repère',iron,(.1675,(k-3)*.008,1.58),(.002,.003,.008))
    export('hq-bois')
    begin('02 | Transformateur monophasé')
    for z in [8.18,8.81]:
        box('Console',zinc,(-.2,0,z),(.26,.105,.08))
        lathe('Collier',zinc,0,0,[(z-.034,.138),(z+.034,.138)])
    lathe('Cuve',paint,-.49,0,[(8.06,.25),(8.1,.287),(8.9,.287),(8.92,.3)],32)
    for z in (8.12,8.87,8.925):
        lathe('Sertissage',zinc,-.49,0,[(z-.014,.303),(z+.014,.303)],32)
    insulator(-.58,0,8.94)
    pipe('Pont primaire',wire,[(-.58,0,9.1),(-.58,0,9.26),(-.8,.17,9.4),(-1.12,.17,9.96)],.009)
    for z in [8.34,8.52]:
        rod('Traversée',porc,(-.49,.26,z),(-.49,.375,z),.05)
        pipe('Pont secondaire',rubber,[(-.49,.375,z),(-.49,.47,z-.14),(-.22,.46,7.7),(.237,.37,7.73)],.012)
    box('Plaque constructeur',iron,(-.49,-.287,8.41),(.128,.009,.15))
    export('hq-cuve')
    begin('03 | Portée 40,2336 m')
    span=40.2336
    for x,h,r,sag,m in [(-1.12,9.96,.008,.39,wire),(0,10.28,.008,.39,wire),(1.12,9.96,.008,.39,wire),
                        (.237,7.73,.023,.57,rubber),(-.216,6.18,.019,.49,rubber),(.204,5.72,.012,.38,rubber)]:
        pts=[(x,span*(u-.5)-(.175 if h>9 else 0),h-4*sag*u*(1-u)) for u in [i/20 for i in range(21)]]
        pipe('Conducteur %.0f mm'%(2000*r),m,pts,r,8)
    export('hq-portee',(0,span/2,0))
    begin('04 | Cobra SHP')
    lathe('Fût conique',zinc,0,0,[(0,.166),(.11,.162),(.17,.11),(7.37,.063),(7.48,.066)],24)
    lathe('Embase',alu,0,0,[(0,.225),(.05,.225),(.09,.18),(.23,.126)],12,False)
    for i in range(4):
        a=pi/4+i*pi/2
        lathe('Écrou',iron,.18*cos(a),.18*sin(a),[(.05,.023),(.092,.023)],6,False)
    box('Trappe',alu,(-.106,0,.63),(.014,.094,.27))
    for z in [.53,.73]:rod('Vis',iron,(-.118,0,z),(-.108,0,z),.007,6)
    arm=[(0,0,7.43)]+[(1.07*(1-cos(t)),0,7.43+1.07*sin(t)) for t in [i*pi/24 for i in range(1,13)]]+[(2.51,0,8.5)]
    pipe('Crosse cintrée',zinc,arm,.059,16)
    rod('Manchon',alu,(2.25,0,8.5),(2.55,0,8.5),.077,16)
    # Curved die-cast ballast housing and dropped, fluted optical bowl.
    def oval(name,m,profile,flute=False):
        n=64 if flute else 32
        return rings(name,m,[[(x+rx*cos(tau*i/n)*f,ry*sin(tau*i/n)*f,z)
            for i in range(n) for f in [1.015 if flute and i%2 else 1]] for z,x,rx,ry in profile])
    oval('Carter asymétrique',alu,[(8.404,2.83,.426,.175),(8.445,2.79,.469,.201),(8.525,2.79,.468,.205),
          (8.60,2.81,.422,.19),(8.66,2.82,.31,.143),(8.68,2.82,.165,.088)])
    oval('Joint',rubber,[(8.429,2.80,.465,.201),(8.443,2.80,.465,.201)])
    oval('Vasque prismatique',sodium,[(8.247,2.947,.052,.038),(8.26,2.947,.131,.082),(8.30,2.947,.202,.123),
          (8.38,2.947,.245,.153),(8.414,2.947,.249,.159)],True)
    oval('Cerclage',zinc,[(8.39,2.947,.261,.169),(8.424,2.947,.266,.174)])
    box('Loquet',zinc,(3.25,0,8.45),(.036,.063,.085))
    lathe('Photocellule',rubber,2.72,0,[(8.67,.051),(8.743,.049),(8.75,.044)],16)
    export('cobra-shp')
    for ob in coll.objects:
        ob.rotation_euler.z=pi
        ob.location=(12.70,-1.8288,0)
    begin('05 | Puisard de rive')
    box('Ombre sous grille',iron,(0,0,-.036),(.47,.69,.02))
    for s in [-1,1]:
        box('Cadre',iron,(s*.234,0,-.022),(.034,.72,.044))
        box('Cadre',iron,(0,s*.34,-.022),(.44,.04,.044))
    for i in range(11):
        box('Barreau',iron,(0,(i-5)*.06,-.014),(.44,.029,.028))
    box('Raidisseur',iron,(0,0,-.016),(.025,.64,.027))
    export('puisard',(10.14,-9.1168,0))
    # Second pole is a linked instance. The file opens as a real street section.
    inst=bpy.data.objects.new('Poteau suivant',None)
    inst.instance_type='COLLECTION'
    inst.instance_collection=scene.collection.children[0]
    inst.location=(0,span,0)
    scene.collection.objects.link(inst)
    scene.world=bpy.data.worlds.new('Ciel')
    scene.world.color=(.35,.41,.49)
    scene.render.engine='CYCLES'
    scene.cycles.samples=8
    sun=bpy.data.lights.new('Soleil','SUN')
    sun.energy=3.2
    light=bpy.data.objects.new('Soleil',sun)
    scene.collection.objects.link(light)
    light.rotation_euler=(.55,.64,.28)
    for area in bpy.context.screen.areas:
        if area.type=='VIEW_3D':
            view=area.spaces.active
            view.region_3d.view_location=(6,1,5)
            view.region_3d.view_distance=18
            view.shading.color_type='TEXTURE'
            view.overlay.show_overlays=False
    scene.render.resolution_x=1280
    scene.render.resolution_y=960
    scene.render.resolution_percentage=100
    cam=bpy.data.objects.new('Rue',bpy.data.cameras.new('Rue'))
    scene.collection.objects.link(cam)
    scene.camera=cam
    cam.location=(13,-22,6)
    cam.rotation_euler=(Vector((6,0,5))-cam.location).to_track_quat('-Z','Y').to_euler()
    scene.render.filepath='//rue.png'
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(ROOT/'patches/Reseaux-Quebec-1994.blend'),compress=True)
    print('BINDINGS',json.dumps(sources,ensure_ascii=False))
