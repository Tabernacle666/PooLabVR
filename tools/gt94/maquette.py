"""blender -b -t 4 -P tools/gt94/maquette.py -- GT94.blend [rally] [up] [render]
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
apple=mat('Pomme',(.17,.42,.007),.58,.23)
black=mat('Joints',(.009,.009,.01))
rubber=mat('Gomme',(.022,.021,.02),0,.68)
glass=mat('Fume',(.54,.61,.58),0,.12,.88)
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
# Body stations: longitudinal, half beam, centre height, crown of wing.
stations=[(-2.22,.74,.49,.48),(-2.08,.82,.55,.57),(-1.75,.898,.634,.716),
          (-1.24,.928,.698,.793),(-.76,.88,.746,.77),(-.48,.865,.75,.75),
          (.48,.882,.77,.79),(1.24,.987,.8,.90),(1.76,.95,.785,.853),
          (2.02,.876,.828,.83),(2.1,.82,.8,.796)]
def profile(x):
    for a,c in zip(stations,stations[1:]):
        if x<=c[0]+1e-6:
            t=(x-a[0])/(c[0]-a[0])
            return [u+(v-u)*t for u,v in zip(a[1:],c[1:])]
xs=[-2.22+4.32*i/216 for i in range(217)]
for s in (-1,1):
    rows=[]
    for x in xs:
        w,h,z=profile(x)
        d=abs(abs(x)-1.24)
        low=.145 if d>.38 else .34+m.sqrt(max(0,.38**2-d*d))
        k=min(.085,(z-low)*.45)
        row=[(w-.036,low),(w,low+.016),(w,z-k),(w-.028,z-.014),(w-.085,z)]
        if x<-.74 or x>1.66:row.extend([(.55,h+.008),(0,h)])
        else:row.extend([(.762,h),(.74,h)])
        rows.append([(x,s*y,v) for y,v in row])
    sheet('Flanc',rows if s==1 else rows[::-1],apple)
    box('Jupe',(0,s*.865,.166),(1.714,.102,.094),apple,.028)
    box('Retro',(-.49,s*.959,.85),(.16,.19,.093),apple,.04)
    box('Bras',(-.49,s*.862,.8),(.07,.14,.08),black)
    box('Poignee',(.52,s*.89,.717),(.155,.022,.035),black)
    box('Clignotant',(-2.223,s*.604,.39),(.016,.218,.047),amber)
    box('Optique',(-1.927,s*.597,.626 if up else .606),(.247,.26,.148 if up else .025),black,(.01), (0,0 if up else -.24,0))
    if up:box('Phare',(-2.056,s*.597,.636),(.016,.226,.103),white)
    box('Trappe',(-1.927,s*.597,.705 if up else .618),(.242,.249,.018),apple,.007,(0,0 if up else -.24,0))
    box('Assise',(.265,s*.385,.356),(.54,.51,.134),cream,.06)
    box('Dossier',(.54,s*.385,.639),(.148,.51,.617),tan,.07,(0,.21,0))
    box('Appui',(.608,s*.385,1.005),(.134,.31,.18),cream,.055)
    for q in (-1,1):box('Renfort',(.485,s*.385+q*.217,.66),(.18,.082,.535),cream,.04,(0,.21,0))
    box('Porte',(.13,s*.77,.523),(1.56,.113,.47),tan,.05)
    for x,width in [(-1.24,.225 if rally else .245),(1.24,.275 if rally else .315)]:
        rear=x>0
        box('Passage',(x,s*.53,.362),(.738,.05,.462),rubber,.024)
        R=(.2032+width*(.45 if rear else .55)) if rally else (.2159+width*(.35 if rear else .45))
        lip=.2032 if rally else .2159
        y=s*((.961 if rear else .906)-width/2)
        face=y+s*width/2
        hub=face-s*(.096 if rear else .046)
        def lathe(name,section,material):
            sheet(name,[[(x+r*m.cos(t),y+s*v,R+r*m.sin(t)) for v,r in section]
                        for t in [i*m.pi/48 for i in range(97)]],material)
        u=width/2
        lathe('Pneu',[(-u,lip),(-u,R-.038),(-u+.023,R-.008),(u-.023,R-.008),(u,R-.038),(u,lip),(-u,lip)],rubber)
        lathe('Jante',[(-u,lip),(u,lip),(u,lip-.012),(-u,lip-.012)],rim)
        ring('Bord',(x,face,R),lip-.009,.009,bolt if rally else rim)
        ring('Moyeu',(x,hub,R),.042,.038,rim)
        for i in range(5):
            t=i*m.tau/5
            box('Branche',(x+.121*m.cos(t),hub,R+.121*m.sin(t)),(.175,.04,.078 if rally else .052),rim,.012,(0,-t,0))
            box('Ecrou',(x+.049*m.cos(t),hub+s*.038,R+.049*m.sin(t)),(.019,.017,.019),bolt,.004)
        if rally:
            for i in range(44):
                t=i*m.tau/44
                for j in (-1,1):
                    box('Crampon',(x+(R-.007)*m.cos(t),y+j*u*.44,R+(R-.007)*m.sin(t)),(.014,u*.86,.028),rubber,.003,(0,-t,j*.19))
        else:
            for j in (-.6,-.2,.2,.6):ring('Bande',(x,y+j*u ,R),R-.011,.005,black)
    ring('Sortie',(2.135,s*.068,.235),.053,.008,steel,(0,m.pi/2,0))
    box('Fond echappement',(2.122,s*.068,.235),(.014,.094,.094),black,.006)
box('Nez',(-2.166,0,.312),(.108,1.5,.35),apple,.05)
box('Air',(-2.224,0,.276),(.026,1.027,.136),black)
box('Levre',(-2.18,0,.146),(.16,1.59,.044),apple)
box('Poupe',(2.023,0,.485),(.158,1.667,.616),apple,.074)
box('Feu',(2.104,0,.65),(.03,1.635,.065),red)
box('Moquette',(.304,0,.204),(2.29,1.54,.08),tan)
box('Tablette',(1.172,0,.731),(1.02,1.54,.102),tan)
box('Planche',(-.54,0,.639),(.404,1.54,.23),tan,.085)
box('Compteurs',(-.33,-.384,.685),(.064,.58,.168),black)
box('CRT',(-.31,.068,.628),(.112,.268,.196),black)
for i in range(6):
    box('Tuile',(-.25,.068+(i%3-1)*.079,.628+(.5-i//3)*.078),(.006,.06,.054),amber)
ring('Volant',(-.061,-.385,.634),.168,.019,tan,(0,1.27,0))
box('Klaxon',(-.061,-.385,.634),(.05,.322,.066),tan)
roof=[(-.765,.746,.785),(-.14,1.168,.631),(.045,1.207,.606),(.59,1.203,.612),(.767,1.163,.635),(1.68,.784,.793)]
def arch(st):
    x,z,w=st
    return [(x,-w,z-.02),(x,0,z+.015),(x,w,z-.02)]
sheet('Vitrage',[arch(st) for st in roof[::-1]],glass)
box('T',(.311,0,1.22),(.86,.085,.034),black)
for s in (-1,1):
    sheet('Vitre laterale',[[(x,s*w,z-.02),(x,s*.797,profile(x)[1]-.02)] for x,z,w in (roof if s==1 else roof[::-1])],glass)
    for i,(x,z,w) in enumerate(roof):
        if i in [1,4]:
            sheet('Montant',[[ (x+d,s*w,z),(x+d+(-.61 if i==1 else .91),s*.805,.748)] for d in [-.036,.036]],apple)
    sheet('Rail', [[(x,s*(w-.027),z),(x,s*(w+.008),z-.026)] for x,z,w in roof],black)
box('Arceau',(.685,0,1.203),(.134,1.25,.042),apple)
def point(o,target):o.rotation_euler=(Vector(target)-o.location).to_track_quat('-Z','Y').to_euler()
b.ops.object.camera_add(location=(-6,-4.9,2.52))
scene.camera=b.context.object
scene.camera.data.lens=60
point(scene.camera,(0,0,.58))
scene.world=b.data.worlds.new('Studio')
scene.world.color=(.47,.47,.47)
for pos in [(-3,-4,6),(2,4,4)]:
    b.ops.object.light_add(type='AREA',location=pos)
    o=b.context.object
    o.data.energy=700
    o.data.size=5
    point(o,(0,0,0))
scene.render.engine='CYCLES'
scene.cycles.use_denoising=False
scene.cycles.samples=24
scene.render.resolution_x=880
scene.render.resolution_y=520
scene.render.filepath=b.path.abspath(output)+'.png'
b.ops.wm.save_as_mainfile(filepath=output)
if 'render' in args:b.ops.render.render(write_still=True)
