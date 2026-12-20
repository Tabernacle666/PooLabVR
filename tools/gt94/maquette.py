"""blender -b -t 4 -P tools/gt94/maquette.py -- GT94.blend [rally] [up] [side|t-top|all] [render] [rear]
Creates a new scene. Metres, nose toward -X, driver at -Y.
"""
import bpy as b, sys, math as m
from mathutils import Vector
args=sys.argv[sys.argv.index('--')+1:]
output=args[0]
rally='rally' in args
up='up' in args
b.ops.wm.read_factory_settings(use_empty=True)
scene=b.context.scene
def mat(name,c,metal=0,rough=.4,glass=0):
    a=b.data.materials.new(name)
    a.use_nodes=True
    p=a.node_tree.nodes.get('Principled BSDF').inputs
    a.diffuse_color=p['Base Color'].default_value=(*c,1)
    p['Metallic'].default_value=metal
    p['Roughness'].default_value=rough
    p['Transmission Weight'].default_value=glass
    if metal:p['Coat Weight'].default_value=.55
    return a
apple=mat('Pomme',(.142,.365,.004),.68,.205)
black=mat('Joints',(.009,.009,.01))
rubber=mat('Gomme',(.022,.021,.02),0,.68)
glass=mat('Fume',(.034,.05,.045),.15,.13,.0)
red=mat('Rubis',(.8,.006,.003),.3,.19)
tan=mat('Suede',(.45,.29,.16),0,.82)
cream=mat('Tissu',(.75,.55,.32))
amber=mat('Ambre',(1,.36,.01))
white=mat('Ivoire',(.95,.91,.8),.15)
rim=white if rally else mat('Bronze',(.52,.26,.09),.77,.25)
bolt=mat('Mauve',(.39,.04,.58),.4) if rally else black
steel=mat('Acier',(.31,.31,.32),.8)
def part(n,a):
    o=b.context.object
    o.name=n
    o.data.materials.append(a)
    return o
def box(n,pos,size,a,r=.012,rot=(0,0,0)):
    b.ops.mesh.primitive_cube_add(size=1,location=pos)
    o=part(n,a)
    for v in o.data.vertices:v.co=Vector([x*y for x,y in zip(v.co,size)])
    o.rotation_euler=rot
    if r:
        mod=o.modifiers.new('Rayon','BEVEL')
        mod.width=min(r,min(size)*.46)
        mod.segments=4
    return o
def ring(n,pos,R,r,a,axis=(m.pi/2,0,0)):
    b.ops.mesh.primitive_torus_add(location=pos,rotation=axis,major_radius=R,minor_radius=r,major_segments=64)
    return part(n,a)
def sheet(n,rows,a,smooth=True):
    w=len(rows[0])
    f=[(i,i+1,i+1+w,i+w) for i in range((len(rows)-1)*w) if (i+1)%w]
    mesh=b.data.meshes.new(n)
    mesh.from_pydata(sum(rows,[]),[],f)
    o=b.data.objects.new(n,mesh)
    scene.collection.objects.link(o)
    mesh.materials.append(a)
    for p in mesh.polygons:p.use_smooth=smooth
    return o
# Sculpt one control cage. Ordered stations flow from the nose to the tail.
# x, half width, shoulder height, centre height, pillar base, roof edge
stations=[
 (-2.22,.826,.457,.456,.71,.60),
 (-2.19,.841,.484,.482,.71,.60),
 (-2.09,.86,.524,.517,.72,.61),
 (-2.055,.87,.539,.525,.73,.62),
 (-1.795,.908,.659,.579,.751,.633),
 (-1.66,.923,.72,.61,.76,.635),
 (-1.35,.946,.813,.664,.77,.637),
 (-1.06,.941,.813,.71,.78,.647),
 (-.855,.92,.782,.73,.79,.648),
 (-.797,.911,.773,.742,.79,.646),
 (-.745,.902,.763,.766,.79,.64),
 (-.555,.881,.751,.887,.783,.635),
 (-.218,.868,.74,1.114,.781,.621),
 (-.119,.866,.741,1.177,.78,.612),
 (-.038,.865,.745,1.211,.778,.609),
 (.043,.866,.75,1.224,.776,.608),
 (.515,.889,.785,1.235,.775,.611),
 (.598,.9,.8,1.222,.776,.614),
 (.688,.919,.824,1.204,.779,.615),
 (.784,.938,.845,1.169,.781,.618),
 (1.04,.987,.903,1.055,.789,.626),
 (1.35,1.004,.922,.926,.794,.63),
 (1.54,.997,.897,.852,.79,.641),
 (1.655,.989,.875,.816,.78,.641),
 (1.75,.976,.864,.808,.77,.64),
 (1.942,.948,.853,.826,.761,.63),
 (2.048,.921,.868,.873,.745,.618),
 (2.09,.905,.852,.857,.735,.61),
 (2.11,.894,.824,.823,.725,.60)]
# Each half row starts at the spine. Centre and end vertices are shared.
# Material regions follow the same cage through Catmull-Clark subdivision.
import bmesh
smoke=mat('Toit fume',(.012,.017,.024),.27,.12)
def tint(material,f):
    nodes=material.node_tree.nodes
    links=material.node_tree.links
    mix=nodes.new('ShaderNodeMixShader')
    trans=nodes.new('ShaderNodeBsdfTransparent')
    mix.inputs[0].default_value=f
    links.new(nodes.get('Principled BSDF').outputs[0],mix.inputs[1])
    links.new(trans.outputs[0],mix.inputs[2])
    links.new(mix.outputs[0],nodes.get('Material Output').inputs[0])
tint(glass,.38)
tint(smoke,.25)
sideglass=glass.copy()
sideglass.name='Vitres mobiles'
lid=apple.copy()
lid.name='Trappes'
materials=[apple,black,glass,sideglass,smoke,red,lid,amber,white]
verts=[]
faces=[]
indices=[]
def v(p):
    verts.append(p)
    return len(verts)-1
def face(ids,idx=0):
    faces.append(ids)
    indices.append(idx)
def strip(a,c,material):
    for j in range(len(a)-1):
        face([a[j],a[j+1],c[j+1],c[j]],material(j))
def mix(a,c,u):return a+(c-a)*u
def clamp(t):return max(0.,min(t,1.))
def zone(i,j):
    if 3<=i<4 and 2<=j<8:return 6
    if 10<=i<14 and j<4:return 2
    if 18<=i<23 and j<4:return 2
    if 15<=i<17 and 1<=j<4:return 4
    if 11<=i<17 and 6<=j<8:return 3
    if 10<=i<18 and 4<=j<9:return 1
    if 9<=i<24 and j<5:return 1
    if 18<=i<23 and j==5:return 1
    return 0
rows={}
for i,(x,w,h,z,base,edge) in enumerate(stations):
    crown=max(0.,z-h)
    cabin=clamp(crown/.084)
    # A shallow central bonnet valley with two rising fender crowns.
    def top(j):
        flat=[0,.045,.465,.54,.585,.61,.641,.685,.727,.76,.79]
        flat=[q*w/.92 for q in flat]
        arch=[0,.047,edge*.76,edge-.041,edge,edge+.02,edge+.044,base-.037,base-.017,base,base+.016]
        y=mix(flat[j],arch[j],cabin)
        a=z+(h-z)*[0,0,.025,.09,.2,.34,.52,.76,.93,1,1][j]
        c=[z,z,z-.011,z-.022,z-.031,z-.045,z-.081,h+.063,h+.027,h+.012,h+.009][j]
        zz=mix(a,c,cabin)
        # Round the plan view and sweep the glazing around the driver.
        sweep=.152*clamp((-x-1.54)/.68)-.174*clamp((x-1.54)/.57)
        dx=sweep*(y/w)**3
        if 9<=i<=14:dx+=.105*(y/base)**3
        if 18<=i<=23:dx-=.116*(y/base)**3
        return (x+dx,y,zz)
    # From shoulder down to the floor. Lower ledge is part of the same skin.
    flank=[(w-.057,h+.006),(w-.03,h-.028),(w-.004,h-.092),
           (w,h-.122),(w,h-.164),(w-.003,h-.179),
           (w-.012,mix(h-.18,.2,.43)),(w-.033,.263),(w-.044,.232),
           (w-.04,.197),(w+.002,.168),(w+.005,.129),(w-.014,.114),(w-.092,.114)]
    sweep=.152*clamp((-x-1.54)/.68)-.174*clamp((x-1.54)/.57)
    # Roll the lower rear bumper inward, leaving a full shoulder above.
    tuck=clamp((x-1.45)/.54)
    flank=[(y-.061*tuck*clamp((.52-zz)/.35),zz+.048*tuck*clamp((.38-zz)/.2)) for y,zz in flank]
    section=[top(j) for j in range(11)]+[(x+sweep*(y/w)**3,y,zz) for y,zz in flank]
    for s in (1,-1):
        r=[rows[i,1][0] if j==0 and s==-1 else v((xx,s*y,zz)) for j,(xx,y,zz) in enumerate(section)]
        rows[i,s]=r
        if i:strip(rows[i-1,s],r,lambda j:zone(i-1,j))
    if i:face([rows[i-1,1][-1],rows[i,1][-1],rows[i,-1][-1],rows[i-1,-1][-1]],1)
# Wrap both bumpers down from the top panel. The corner vertices belong
# to both the side wall and the fascia, including the integral chin.
for i in (0,len(stations)-1):
    front=i==0
    x,w,h,z,_,_=stations[i]
    for s in (1,-1):
        row=rows[i,s]
        prev=row[:11]
        for k in range(11,len(row)):
            xe,ye,ze=verts[row[k]]
            deltas=[.008,.016,.02,.018,.016,.015,.009,-.008,-.016,-.016,.012,.015,.006,-.06]
            xc=x+(-1 if front else 1)*deltas[k-11]
            if not front:xc-=.093*clamp((.45-ze)/.255)
            cur=[]
            for j in range(10):
                f=[0,.061,.58,.68,.733,.765,.804,.857,.912,.951][j]
                xx=mix(xc,xe,f**3)
                zz=ze
                if front and k in (17,18,19) and j<=2:xx+=.047
                if not front and k in (14,15):xx-=.012
                if front and k in (16,17,18,19,20):zz=[.31,.299,.206,.188,.172][k-16]
                if not front and k>16:zz+=.048*(1-f)**3*clamp((k-16)/3)
                cur.append(cap[k][0] if s<0 and not j else v((xx,f*ye,zz)))
            cur.append(row[k])
            if s==1:
                if k==11:cap={}
                cap[k]=cur
            def fascia(j):
                if not front and k==15:return 5
                if not front and k>=21:return 1
                if not front and k in (14,16):return 1
                if front and k==15 and 3<=j<9:return 7
                if front and 17<=k<=19 and j<3:return 1
                if front and k==18 and 4<=j<=6:return 8
                return 0
            strip(prev,cur,fascia)
            prev=cur
        if s==1:bottom=prev
    face(bottom+prev[:0:-1],1)
mesh=b.data.meshes.new('GT94')
mesh.from_pydata(verts,[],faces)
for a in materials:mesh.materials.append(a)
for p,k in zip(mesh.polygons,indices):
    p.material_index=k
    p.use_smooth=True
def check(mesh):
    bm=bmesh.new()
    bm.from_mesh(mesh)
    assert all(e.is_manifold for e in bm.edges)
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    assert bm.calc_volume()>0
    bm.to_mesh(mesh)
    bm.free()
check(mesh)
body=b.data.objects.new('Coque GT94',mesh)
scene.collection.objects.link(body)
# Keep the editable, pre-cut cage in the file without rendering it.
cage=body.copy()
cage.data=mesh.copy()
cage.name='Volume de controle'
scene.collection.objects.link(cage)
cage.hide_viewport=cage.hide_render=True
b.context.view_layer.objects.active=body
body.select_set(True)
sub=body.modifiers.new('Galbe','SUBSURF')
sub.levels=sub.render_levels=2
b.ops.object.modifier_apply(modifier=sub.name)
# Recessed wheel wells, machined out of the finished volume.
for x in (-1.24,1.24):
    for s in (-1,1):
        b.ops.mesh.primitive_cylinder_add(vertices=112,radius=.355,depth=.9,
            location=(x,s*.978,.323),rotation=(m.pi/2,0,0))
        tool=b.context.object
        # Continue the cut to the sill, easing outwards below hub level.
        for q in tool.data.vertices:
            if q.co.y<0:
                q.co.x=m.copysign(.355+.012*(-q.co.y/.355)**2,q.co.x)
                q.co.y*=1.26
        tool.data.materials.append(rubber)
        b.context.view_layer.objects.active=body
        mod=body.modifiers.new('Arche','BOOLEAN')
        mod.operation='DIFFERENCE'
        mod.solver='EXACT'
        mod.object=tool
        mod.material_mode='TRANSFER'
        b.ops.object.modifier_apply(modifier=mod.name)
        b.data.objects.remove(tool,do_unlink=True)
check(body.data)
for p in body.data.polygons:p.use_smooth=p.material_index!=9
# Split normals around the wells to preserve the highlights on the outer skin.
bm=bmesh.new()
bm.from_mesh(body.data)
for e in bm.edges:
    if e.calc_face_angle(0.)>.78:e.smooth=False
bm.to_mesh(body.data)
bm.free()
# Extract only moving regions from their original faces, keeping the
# closed-position silhouette exactly on the master surface.
def extract(material,name,sign):
    bm=bmesh.new()
    bm.from_mesh(body.data)
    selected=[f for f in bm.faces if f.material_index==material and f.calc_center_median().y*sign>0]
    assert selected
    ids={q for f in selected for q in f.verts}
    mapping={q:j for j,q in enumerate(ids)}
    me=b.data.meshes.new(name)
    me.from_pydata([q.co[:] for q in ids],[],[[mapping[q] for q in f.verts] for f in selected])
    me.materials.append(materials[material])
    for p in me.polygons:p.use_smooth=True
    bmesh.ops.delete(bm,geom=selected,context='FACES')
    bm.to_mesh(body.data)
    bm.free()
    o=b.data.objects.new(name,me)
    scene.collection.objects.link(o)
    return o
for s in (-1,1):
    for idx,key in [(3,'side'),(4,'t-top')]:
        panel=extract(idx,key,s)
        panel.hide_render=panel.hide_viewport=key in args or 'all' in args
    cover=extract(6,'Phare escamotable',s)
    pivot=Vector((-1.768,s*.587,.628))
    for q in cover.data.vertices:q.co-=pivot
    cover.location=pivot
    thick=cover.modifiers.new('Bord','SOLIDIFY')
    thick.thickness=.006
    # The optics move with the lid, about its rear hinge.
    cover.rotation_euler.y=.61
    b.context.view_layer.update()
    inv=cover.matrix_world.inverted()
    frame=box('Optique',(-1.894,s*.582,.57),(.18,.204,.163),black,.023)
    lamps=[box('Phare',(-1.986,s*.582+j*.048,.613),(.016,.088,.072),white,.007)
           for j in (-1,1)]
    for o in [frame]+lamps:
        o.parent=cover
        o.matrix_parent_inverse=inv
        # A short cam travel stows the reflector below the curved bonnet.
        o.location.z-=.086
        driver=o.driver_add('location',2).driver
        var=driver.variables.new()
        var.name='lift'
        var.targets[0].id=cover
        var.targets[0].data_path='rotation_euler[1]'
        driver.expression=f'{o.location.z} + 0.086 * min(1,max(0,lift/0.61))'
    cover.rotation_euler.y=.61 if up else 0.
    # Aero mirror
    b.ops.mesh.primitive_uv_sphere_add(segments=32,ring_count=16,location=(-.473,s*.944,.832))
    o=part('Retro',apple)
    o.scale=(.09,.121,.052)
    for p in o.data.polygons:p.use_smooth=True
    box('Bras',(-.48,s*.85,.805),(.059,.16,.044),black,.021,(s*.37,0,0))
    box('Assise',(.265,s*.385,.356),(.54,.51,.134),cream,.06)
    box('Dossier',(.54,s*.385,.639),(.148,.51,.617),tan,.07,(0,.21,0))
    box('Appui',(.608,s*.385,1.005),(.134,.31,.18),cream,.055)
    for q in (-1,1):box('Renfort',(.485,s*.385+q*.217,.66),(.18,.082,.535),cream,.04,(0,.21,0))
    box('Porte',(.13,s*.739,.497),(1.56,.092,.43),tan,.05)
    for x,width in [(-1.24,.225 if rally else .245),(1.24,.275 if rally else .315)]:
        rear=x>0
        box('Passage',(x,s*.53,.362),(.738,.05,.462),rubber,.024)
        R=(.2032+width*(.45 if rear else .55)) if rally else (.2159+width*(.35 if rear else .45))
        lip=.2032 if rally else .2159
        y=s*((.966 if rear else .915)-width/2)
        face=y+s*width/2
        hub=face-s*(.096 if rear else .046)
        def lathe(name,section,material):
            sheet(name,[[(x+r*m.cos(t),y+s*v,R+r*m.sin(t)) for v,r in section]
                        for t in [i*m.pi/48 for i in range(97)]],material)
        u=width/2
        lathe('Pneu',[(-u,lip),(-u,R-.038),(-u+.023,R-.008),(u-.023,R-.008),(u,R-.038),(u,lip),(-u,lip)],rubber)
        lathe('Jante',[(-u,lip),(u,lip),(u,lip-.012),(-u,lip-.012)],rim)
        ring('Bord',(x,face,R),lip-.009,.009,bolt if rally else rim)
        b.ops.mesh.primitive_cylinder_add(vertices=64,radius=.158,depth=.018,location=(x,hub-s*.041,R),rotation=(m.pi/2,0,0))
        part('Disque',steel)
        ring('Piste',(x,hub-s*.031,R),.139,.002,black)
        box('Etrier',(x+.125,hub-s*.029,R),(.059,.041,.133),black,.015)
        ring('Moyeu',(x,hub,R),.042,.038,rim)
        for i in range(5):
            t=i*m.tau/5
            box('Branche',(x+.121*m.cos(t),hub,R+.121*m.sin(t)),(.175,.04,.081 if rally else .066),rim,.012,(0,-t,0))
            box('Ecrou',(x+.049*m.cos(t),hub+s*.038,R+.049*m.sin(t)),(.019,.017,.019),bolt,.004)
        if rally:
            for i in range(44):
                t=i*m.tau/44
                for j in (-1,1):
                    box('Crampon',(x+(R-.007)*m.cos(t),y+j*u*.44,R+(R-.007)*m.sin(t)),(.014,u*.86,.028),rubber,.003,(0,-t,j*.19))
        else:
            for j in (-.6,-.2,.2,.6):ring('Bande',(x,y+j*u ,R),R-.011,.005,black)
    ring('Sortie',(2.092,s*.068,.235),.053,.008,steel,(0,m.pi/2,0))
    box('Fond echappement',(2.084,s*.068,.235),(.014,.094,.094),black,.006)
box('Moquette',(.304,0,.204),(2.29,1.54,.08),tan)
box('Tablette',(1.172,0,.731),(1.02,1.54,.102),tan)
box('Planche',(-.54,0,.639),(.404,1.54,.23),tan,.085)
box('Compteurs',(-.33,-.384,.685),(.064,.58,.168),black)
box('CRT',(-.31,.068,.628),(.112,.268,.196),black)
phosphor=mat('Phosphore',(1,.34,.012))
emission=phosphor.node_tree.nodes.get('Principled BSDF').inputs
emission['Emission Color'].default_value=(1.,.28,.009,1.)
emission['Emission Strength'].default_value=2.
def trace(name,origin,points):
    curve=b.data.curves.new(name,'CURVE')
    curve.dimensions='3D'
    curve.bevel_depth=.00083
    line=curve.splines.new('POLY')
    line.points.add(len(points)-1)
    for p,(u,vv) in zip(line.points,points):
        p.co=(0,u*.019,vv*.019,1)
    curve.materials.append(phosphor)
    o=b.data.objects.new(name,curve)
    scene.collection.objects.link(o)
    o.location=origin
def polar(t,r):return (r*m.cos(t),r*m.sin(t))
def circle(r):return [polar(i*m.pi/16,r) for i in range(33)]
def spokes(r1,r2,n):
    return [[polar(i*m.tau/n,r) for r in (r1,r2)] for i in range(n)]
icons={
    'SUNNY':[circle(.58)]+spokes(.75,1,8),
    'AUTO':[[(-1,-1),(-.59,1)],[(1,-1),(.59,1)],[(-.55,-.5),(-.55,0),(-.32,.44),(.32,.44),(.55,0),(.55,-.5),(-.55,-.5)]],
    'LIVE':[circle(1),[(0,.76),(0,0),(.51,-.31)]],
    'WINDOWS':[[(-1,.23),(-.43,.92),(.96,.92),(.96,.23),(-1,.23)],[(0,-.01),(0,-.94)],[(-.4,-.53),(0,-.94),(.4,-.53)]],
    'RESCUE':[[(0,1),(0,-.13),(.48,-.36),(.47,-.72),(.22,-.98),(-.3,-.94),(-.57,-.56)], [(-.4,.99),(.4,.99)]],
    'LIGHTS':[[(0,-.8),(0,.8),(.58,.7),(.93,.34),(.93,-.34),(.58,-.7),(0,-.8)]]+[[(-1,y),(-.19,y)] for y in (-.55,0,.55)],
    'WHEELS':[circle(1),circle(.24)]+spokes(.24,.96,5)}
for i,(key,paths) in enumerate(icons.items()):
    origin=(-.251,.068+((i%4)-1.5)*.062,.628+(.5-i//4)*.078)
    for path in paths:trace(key,origin,path)
ring('Volant',(-.061,-.385,.634),.168,.019,tan,(0,1.27,0))
box('Klaxon',(-.061,-.385,.634),(.05,.322,.066),tan)
def point(o,target):o.rotation_euler=(Vector(target)-o.location).to_track_quat('-Z','Y').to_euler()
b.ops.object.camera_add(location=(-6.14,-5.84,1.93))
scene.camera=b.context.object
scene.camera.data.lens=64
point(scene.camera,(-.08,0,.57))
scene.world=b.data.worlds.new('Studio')
scene.world.color=(.062,.065,.071)
b.ops.mesh.primitive_plane_add(size=1200,location=(0,0,-.003))
part('Cyclorama',mat('Sol',(.063,.061,.06),.02,.52))
for pos,power,w,h in [((-2,-3,6),390,5,.72),((1,4,4),530,6,.85),((4,-2,3.5),320,3,.5),((-5,1,2.1),140,3,1.4),((0,-5,1.7),80,5,.35)]:
    b.ops.object.light_add(type='AREA',location=pos)
    o=b.context.object
    o.data.energy=power
    o.data.shape='RECTANGLE'
    o.data.size=w
    o.data.size_y=h
    point(o,(0,0,.4))
scene.render.engine='CYCLES'
scene.cycles.use_denoising=False
scene.cycles.samples=14 if "draft" in args else 128
scene.render.resolution_x=960 if 'draft' in args else 1440
scene.render.resolution_y=540 if 'draft' in args else 810
scene.render.filepath=b.path.abspath(output)+'.png'
b.ops.wm.save_as_mainfile(filepath=output,compress=True)
if 'render' in args:b.ops.render.render(write_still=True)
if 'rear' in args:
    scene.camera.location=(5.7,-5.65,2.12)
    point(scene.camera,(.11,0,.56))
    scene.render.filepath=b.path.abspath(output)+'-rear.png'
    b.ops.render.render(write_still=True)
