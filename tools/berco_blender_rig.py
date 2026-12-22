"""Berco 48. Blender 4.3, metric, +Y forward. Build the parked implement.
blender -b --factory-startup --python-exit-code 1 -P tools/berco_blender_rig.py -- build/berco
"""
from pathlib import Path
from math import pi, tau, sin, cos, sqrt, radians, asin
from collections import defaultdict
import sys
import bpy
import bmesh
from mathutils import Vector, Matrix

sys.path.insert(0,str(Path(__file__).resolve().parent))
out=Path(sys.argv[sys.argv.index('--')+1]).resolve()
out.mkdir(parents=True,exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene
scene.unit_settings.system='METRIC'
scene.render.engine='CYCLES'
scene.world=bpy.data.worlds.new('World')
V=Vector
X,Y,Z=V((1,0,0)),V((0,1,0)),V((0,0,1))
I=Matrix.Identity(3)
def rot(axis,angle):
    return Matrix.Rotation(angle,3,axis)

def paint(name,hexcode,metal=.45,rough=.34):
    m=bpy.data.materials.new('Berco '+name)
    m.use_nodes=True
    color=[(int(hexcode[i:i+2],16)/255.)**2.2 for i in (0,2,4)]+[1.]
    m.diffuse_color=color
    bs=m.node_tree.nodes.get('Principled BSDF')
    for key,value in [('Base Color',color),('Metallic',metal),('Roughness',rough)]:
        bs.inputs[key].default_value=value
    return m

body=paint('Noir émaillé','30363c',.40,.29)
black=paint('Vis graphite','30353b',.56,.29)
steel=paint('Acier usiné','a1a7af',.76,.3)
cast=paint('Fonte','505862',.67,.4)
zinc=paint('Zinc','d1d3d2',.7,.27)
brass=paint('Bichromaté','b99451',.63,.35)
belt=paint('Courroie','151619',.02,.73)
red=paint('Rouge','cc2717',.28,.3)
gold=paint('Ambre','ffb920',.13,.33)
white=paint('Ivoire','f5f4e8',.1,.4)
origin={}
parts=defaultdict(lambda:[[],[],[],[]])

def pivot(name,pos,parent=None):
    ob=bpy.data.objects.new('BRC_'+name,None)
    scene.collection.objects.link(ob)
    origin[ob]=V(pos)
    ob.empty_display_size=.035
    if parent:
        ob.parent=parent
        ob.location=V(pos)-origin[parent]
    return ob

root=pivot('ROOT',(0,0,.212))
root['width_in']=48
root['interface']='TRX_PLOW_LIFT / TRX_PLOW_YAW neutral'
root['units']='m'
root['mass_lower_bound_lb']=200
root['stage']='parked'
def mesh(node,mat,vertices,faces,smooth=False,edge=0):
    vv,ff,mm,ss=parts[node,edge]
    k=len(vv)
    vv.extend(V(v)-origin[node] for v in vertices)
    for f in faces:
        ff.append([k+i for i in f])
        mm.append(mat)
        ss.append(smooth)

def issue():
    for (parent,edge),(vv,ff,mm,ss) in parts.items():
        meshdata=bpy.data.meshes.new(parent.name+' steel')
        meshdata.from_pydata(vv,[],ff)
        palette=list(dict.fromkeys(mm))
        for m in palette: meshdata.materials.append(m)
        for p,m,s in zip(meshdata.polygons,mm,ss):
            p.material_index=palette.index(m)
            p.use_smooth=s
        bm=bmesh.new()
        bm.from_mesh(meshdata)
        bmesh.ops.recalc_face_normals(bm,faces=bm.faces[:])
        if edge:
            bmesh.ops.bevel(bm,geom=[e for e in bm.edges if e.is_manifold and e.calc_face_angle(0)>.45],
                offset=edge,segments=2,affect='EDGES',clamp_overlap=True)
        bm.to_mesh(meshdata)
        bm.free()
        meshdata.update()
        ob=bpy.data.objects.new(parent.name+('_folds' if edge else '_metal'),meshdata)
        scene.collection.objects.link(ob)
        ob.parent=parent

def sweep(node,mat,rings,cap=True,closed=False,edge=0,smooth=False):
    n=len(rings[0])
    m=len(rings)
    f=[]
    for i in range(m if closed else m-1):
        a=i*n
        b=(i+1)%m*n
        for j in range(n):
            k=(j+1)%n
            f.append([a+j,a+k,b+k,b+j])
    if cap and not closed:
        f.extend([list(reversed(range(n))),list(range((m-1)*n,m*n))])
    mesh(node,mat,[v for r in rings for v in r],f,smooth,edge)

def extr(node,mat,face,d,edge=0):
    sweep(node,mat,[face,[V(v)+V(d) for v in face]],edge=edge)

def box(node,mat,p,d,R=I,edge=0):
    x,y,z=[v*.5 for v in d]
    extr(node,mat,[V(p)+R@V((i*x,j*y,-z)) for i,j in ((-1,-1),(1,-1),(1,1),(-1,1))],R@Z*(2*z),edge)

def basis(axis):
    w=V(axis).normalized()
    u=w.cross(Z if abs(w.z)<.8 else X).normalized()
    return u,w.cross(u),w

def turned(node,mat,p,axis,profile,n=32):
    u,v,w=basis(axis)
    rings=[[V(p)+w*t+(u*cos(i*tau/n)+v*sin(i*tau/n))*r for i in range(n)] for t,r in profile]
    sweep(node,mat,rings,closed=True)

def cyl(node,mat,p,axis,r,length,n=24):
    u,v,w=basis(axis)
    p=V(p)-w*(length*.5)
    extr(node,mat,[p+(u*cos(i*tau/n)+v*sin(i*tau/n))*r for i in range(n)],w*length)

def tube(node,mat,a,b,r,n=12):
    a,b=V(a),V(b)
    cyl(node,mat,(a+b)*.5,b-a,r,(a-b).length,n)

def ring(node,mat,p,axis,inner,outer,h,n=40):
    turned(node,mat,p,axis,[(-h/2,inner),(-h/2,outer),(h/2,outer),(h/2,inner)],n)

def bolt(node,p,axis,r=.007,mat=zinc):
    cyl(node,cast,p,axis,r*1.35,r*.34,12)
    cyl(node,mat,V(p)+V(axis)*(.43*r),axis,r,r*.9,6)

def label(node,string,p,tangent,up,size,mat,italic=0):
    font=bpy.data.curves.new('Marking','FONT')
    font.body=string
    font.align_x='CENTER'
    font.align_y='CENTER'
    font.shear=italic
    font.size=size
    font.resolution_u=3
    font.offset=.00024
    ob=bpy.data.objects.new('Marking',font)
    scene.collection.objects.link(ob)
    data=bpy.data.meshes.new_from_object(ob.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    vertices=[V(p)+tangent*v.co.x+up*v.co.y for v in data.vertices]
    mesh(node,mat,vertices,[list(f.vertices) for f in data.polygons])
    bpy.data.objects.remove(ob,do_unlink=True)
    bpy.data.meshes.remove(data)
    bpy.data.curves.remove(font)

def hazard(node,p,u,v,width,height):
    p=V(p)
    for h,color in ((0,white),(.00035,gold)):
        a=width*.5-h*6
        b=height*.5-h*6
        face=[p+u*(i*a)+v*(j*b)+u.cross(v)*h for i,j in ((-1,-1),(1,-1),(1,1),(-1,1))]
        mesh(node,color,face,[[0,1,2,3]])
    for i in range(4):
        pt=p+u.cross(v)*.00075+u*width*(i-1.5)/4.8
        a=u*width*.04
        b=v*height*.42
        mesh(node,black,[pt-a*1.8-b,pt+a*.2-b,pt+a*1.8+b,pt-a*.2+b],[[0,1,2,3]])

# Curved 48-inch housing, through-opening into the second stage.
axle=.60
height=.249
half=.6096
rotor_y=.317
for s,side in [(-1,'L'),(1,'R')]:
    pivot('INTAKE_'+side,(s*half,.828,0),root)
    cross=[]
    for i in range(65):
        a=i*pi/64
        y=axle-.242*sin(a)
        z=height-.242*cos(a)
        inner=s*sqrt(max(0,.197**2-(z-height)**2))
        dy,dz=-.005*sin(a),-.005*cos(a)
        cross.append([(inner,y,z),(s*half,y,z),(s*half,y+dy,z+dz),(inner,y+dy,z+dz)])
    sweep(root,body,cross)
    # Outer cheek, rolled leading return and skid with slotted adjusters.
    yz=[(.831,.008),(.834,.066),(.799,.455),(.737,.506),(.575,.506),(.42,.46),(.343,.38),(.343,.10),(.451,.019),(.57,.008)]
    extr(root,body,[(s*half,y,z) for y,z in yz],X*s*.007,.002)
    box(root,body,(s*.605,.817,.261),(.027,.019,.446),rot(X,.09),.003)
    box(root,cast,(s*.623,.565,.074),(.012,.166,.112),edge=.003)
    shoe=[(.396,.022),(.441,0),(.706,0),(.775,.034),(.768,.047),(.70,.013),(.445,.013),(.4,.036)]
    extr(root,steel,[(s*.606,y,z) for y,z in shoe],X*s*.064,.003)
    for y in [.52,.61]:
        box(root,black,(s*.63,y,.074),(.003,.018,.080))
        bolt(root,(s*.636,y,.075),X*s,.012)
    for y,z in [(.736,.456),(.396,.347),(.401,.154),(.725,.049),(.52,.458),(.735,.344)]:
        bolt(root,(s*.619,y,z),X*s)
    cyl(root,cast,(s*.624,axle,height),X,.059,.017,12)
    cyl(root,black,(s*.635,axle,height),X,.034,.025)
    cyl(root,steel,(s*.651,axle,height),X,.018,.013,12)
    for i in range(4):
        a=pi*.25+i*pi/2
        bolt(root,(s*.635,axle+.045*cos(a),height+.045*sin(a)),X*s,.008)
    box(root,black,(s*.617,.566,.396),(.003,.247,.064))
    label(root,'BERCO',(s*.620,.566,.398),Y*s,Z,.053,white,.18)
    hazard(root,(s*.620,.457,.30),Y*s,Z,.124,.037)
    # Exterior folded ribs around intake.
    for x in (.245,.541):
        bands=[]
        for i in range(19):
            a=.31+(pi-.31)*i/18
            bands.append([(s*x+w,axle-r*sin(a),height-r*cos(a)) for w,r in
                          ((-.012,.245),(-.009,.259),(.009,.259),(.012,.245))])
        sweep(root,body,bands)
box(root,body,(0,.691,.494),(1.227,.195,.013),edge=.003)
box(root,body,(0,.781,.478),(1.239,.034,.055),edge=.004)
box(root,body,(0,.707,.011),(1.2192,.214,.01))
box(root,steel,(0,.787,.008),(1.2192,.082,.014),edge=.001)
box(root,cast,(0,.827,.007),(1.2192,.003,.012))
for i in range(-5,6):
    bolt(root,(i*.111,.795,.016),Z,.008)
    bolt(root,(i*.111,.734,.502),Z,.006)
for s in (-1,1):
    hazard(root,(s*.508,.799,.48),-X,Z,.163,.033)
box(root,black,(0,.799,.48),(.374,.002,.045))
label(root,'BERCO',(0,.801,.48),-X,Z,.049,white,.23)
label(root,'48',( -.248,.801,.48),-X,Z,.048,gold,.18)
for s in (-1,1):
    box(root,gold,(s*.343,.8,.479),(.103,.002,.007))
    box(root,red,(s*.344,.8,.469),(.102,.002,.004))

# Twin opposing helical ribbon cutters, serrated wear edges and shear bolts.
for s,side in [(-1,'L'),(1,'R')]:
    aug=pivot('AUGER_'+side,(s*.313,axle,height),root)
    aug['turns_per_pto']=.2
    aug['local_axis']='X'
    cyl(aug,cast,(s*.335,axle,height),X,.029,.542)
    for x in (.10,.305,.556):
        cyl(aug,black,(s*x,axle,height),X,.041,.046)
        cyl(aug,zinc,(s*x,axle,height),Z,.005,.093,8)
        bolt(aug,(s*x,axle,height+.045),Z)
    # Half-turn bracing and a continuous double-turn flight.
    for j in range(5):
        a=pi*j+.22
        x=.091+.483*j/4
        radial=Y*cos(a)+Z*sin(a)
        center=X*s*x+Y*axle+Z*height
        box(aug,black,center+radial*.104,(.029,.175,.013),rot(X,a),.002)
        bolt(aug,center+radial*.101+X*s*.015,X*s)
    for k in range(2):
        section=[]
        for i in range(201):
            t=i/200
            a=4*pi*t+.22
            r=.218 if i%5 not in (0,1) else .202
            u=Y*cos(a)+Z*sin(a)
            p=X*s*(.091+.483*t)+Y*axle+Z*height
            section.append([p+u*(r+dr)+X*dx for dx,dr in
                ([(-.006,.119-r),(.006,.119-r),(.006,-.003),(-.006,-.003)] if not k else
                 [(-.006,-.003),(.006,-.003),(.002,0),(-.002,0)])])
        sweep(aug,black if not k else steel,section)
    box(aug,black,(s*.123,axle+.103,height+.022),(.081,.167,.006),rot(X,.22))
# Cast right-angle drive and inspection plug
ring(root,cast,(0,axle,height),X,.031,.075,.110,16)
cyl(root,black,(0,axle,height),X,.079,.012,16)
ring(root,cast,(0,.501,height),Y,.019,.041,.128)
for s in (-1,1):
    ring(root,steel,(s*.061,axle,height),X,.031,.051,.013,16)
    for i in range(6):
        a=i*tau/6
        bolt(root,(s*.056,axle+.061*cos(a),height+.061*sin(a)),s*X,.006)
bolt(root,(0,axle,height+.077),Z,.012,brass)

# Four-vane second stage, central shaft and tangential discharge scroll.
fan=pivot('IMPELLER',(0,rotor_y,height),root)
fan['diameter_m']=.381
fan['turns_per_crank']=.4
fan['local_axis']='-Z (glTF)'
cyl(fan,steel,(0,.319,height),Y,.017,.333)
cyl(fan,black,(0,.26,height),Y,.1905,.008,40)
cyl(fan,cast,(0,.31,height),Y,.042,.122)
for i in range(4):
    R=rot(Y,i*pi/2+.27)
    c=V((0,.317,height))
    for a,b,w,h in [(.106,.012,.164,.009),(.177,.029,.024,.038)]:
        box(fan,cast,c+R@V((a,0,b)),(w,.108,h),R,.002)
    bolt(fan,c+R@V((.17,.055,.026)),Y,.006)
ring(root,body,(0,.236,height),Y,.021,.211,.016,48)
scroll=[]
for i in range(67):
    a=2.48+(tau+1.58-2.48)*i/66
    scroll.append([(r*cos(a),y,height+r*sin(a)) for r,y in
                   ((.205,.234),(.211,.234),(.211,.377),(.205,.377))])
sweep(root,body,scroll)
for s in (-1,1):
    box(root,body,(s*.129,.189,.25),(.031,.085,.046),edge=.003)
    bolt(root,(s*.129,.144,.25),-Y,.01)

# Welded frame and the two ears around the original plow yaw pin.
for s in (-1,1):
    box(root,body,(s*.257,.125,.168),(.043,.51,.052),edge=.003)
    box(root,body,(s*.257,-.018,.324),(.043,.046,.291),edge=.003)
    tube(root,cast,(s*.257,.006,.43),(s*.355,.377,.151),.016)
    box(root,body,(s*.257,.079,.457),(.042,.35,.035),edge=.002)
    for y in (-.047,.085):
        bolt(root,(s*.281,y,.171),s*X,.009)
    # Rear support rollers.
    cyl(root,belt,(s*.302,-.067,.079),X,.079,.052,32)
    cyl(root,cast,(s*.302,-.067,.079),X,.049,.058)
    for x in (.264,.34):
        box(root,body,(s*x,-.059,.126),(.009,.051,.122),edge=.003)
    cyl(root,steel,(s*.302,-.067,.079),X,.013,.094)
    bolt(root,(s*.349,-.067,.079),s*X,.014)
    box(root,body,(s*.306,-.05,.18),(.134,.061,.016),edge=.003)
    # Triangular thrust plates, clear of the lower pulley.
    extr(root,body,[(s*.245,-.083,.191),(s*.245,.066,.191),(s*.245,-.015,.366)],s*X*.008)
box(root,body,(0,-.04,.154),(.513,.078,.052),edge=.004)
box(root,body,(0,-.046,.452),(.54,.264,.014),edge=.003)
for z in (.188,.236):
    box(root,cast,(0,.01,z),(.108,.122,.012),edge=.003)
    ring(root,steel,(0,0,z),Z,.011,.023,.017,20)
for x in (-.249,.249):
    for y in (-.145,.045):bolt(root,(x,y,.462),Z,.008)

# Two V-belts on common sheaves. Pitch radii 43 / 107.5 mm.
engine=pivot('GX390',(0,-.035,.592),root)
pto=pivot('PTO',(0,.127,height),root)
driver=pivot('DRIVER',(0,.127,.592),root)
pto['turns_per_crank']=.4
driver['turns_per_crank']=1.
for ob,z,r in [(driver,.592,.043),(pto,height,.1075)]:
    cyl(ob,cast,(0,.127,z),Y,r-.008,.047,44)
    cyl(ob,steel,(0,.127,z),Y,.026,.062)
    for k in range(6):
        a=k*tau/6
        if ob==pto:
            cyl(ob,black,(.064*cos(a),.103,z+.064*sin(a)),Y,.022,.003,16)
        bolt(ob,((r-.019)*cos(a),.101,z+(r-.019)*sin(a)),-Y,.004,brass)
    for j in (-1,0,1):
        ring(ob,steel,(0,.127+.024*j,z),Y,r-.012,r+.004,.005,48)
    bolt(ob,(0,.095,z),-Y,.015)
strap=pivot('BELTS',(0,.127,.42),root)
strap['pitch_radius_m']=.043
strap['driven_radius_m']=.1075
alpha=asin((.1075-.043)/(.592-height))
for y in (.115,.139):
    path=[]
    for z,r,a,b in [(.592,.043,alpha,pi-alpha),(height,.1075,pi-alpha,tau+alpha)]:
        for i in range(41):
            a0=a+(b-a)*i/40
            path.append([((r+dr)*cos(a0),y+dy,z+(r+dr)*sin(a0)) for dr,dy in
                        ((-.006,-.005),(.005,-.008),(.005,.008),(-.006,.005))])
    sweep(strap,belt,path,closed=True)
    # The belt path is stationary. A printing mark travels on each outer
    # face, including the arcs around the two unequal pulleys.
    splice=pivot('SPLICE_'+('A' if y<.127 else 'B'),(.0486,y,.592),root)
    box(splice,brass,(.0486,y,.592),(.0012,.012,.011))
    box(splice,white,(.0486,y,.604),(.0012,.012,.003))
ring(root,cast,(0,.199,height),Y,.019,.043,.067)
ring(root,steel,(0,.165,height),Y,.018,.035,.009)
for s in (-1,1):
    box(root,body,(s*.131,.20,height),(.194,.034,.037),edge=.003)
    bolt(root,(s*.182,.18,height),-Y,.008)
# Open side guards leave the two belt runs legible.
for s in (-1,1):
    tube(root,body,(s*.139,.094,.179),(s*.068,.094,.637),.006)
    tube(root,body,(s*.139,.094,.179),(s*.139,.228,.179),.006)
    tube(root,body,(s*.068,.094,.637),(s*.068,.159,.637),.006)
tube(root,body,(-.068,.094,.637),(.068,.094,.637),.006)

# Discharge rotates on a bearing. The hinged hood changes elevation separately.
base=V((-.115,.32,.52))
dir=(X+Y).normalized()
side=(X-Y).normalized()
az=pivot('CHUTE_YAW',base,root)
az['neutral_right_deg']=45.
az['local_axis']='Y (glTF)'
ring(root,body,base-Z*.045,Z,.09,.098,.066,48)
ring(root,cast,base-Z*.016,Z,.093,.124,.022,48)
ring(az,steel,base,Z,.091,.125,.009,48)
ring(az,black,base+Z*.013,Z,.093,.116,.02,48)
for j in range(36):
    a=tau*j/36
    box(az,cast,base+V((.126*cos(a),.126*sin(a),.009)),(.015,.011,.012),rot(Z,a))
    if j%6==0: bolt(az,base+V((.109*cos(a),.109*sin(a),.025)),Z,.006)
cyl(root,black,base-X*.158-Z*.043,Z,.032,.064)
cyl(root,cast,base-X*.158+Z*.01,Z,.024,.032)
ring(az,body,base+Z*.074,Z,.09,.098,.116,48)
hinge=base+Z*.42+dir*.042
hood=pivot('DEFLECTOR',hinge,az)
hood['neutral_elevation_deg']=45.
hood['local_axis']='0.707107,0,0.707107 (glTF)'
def channel(ob,centers,width,depth):
    for s in (-1,1):
        lips=[]
        walls=[]
        for p,a in centers:
            t=dir*cos(a)-Z*sin(a)
            walls.append([p+side*s*w+t*h for w,h in ((width,-depth),(width,depth*.62),
                          (width+.005,depth*.62),(width+.005,-depth))])
            lips.append([p+side*s*w+t*h for w,h in ((width,depth*.58),(width+.016,depth*.58),
                          (width+.016,depth*.64),(width,depth*.64))])
        sweep(ob,body,walls)
        sweep(ob,cast,lips)
    sweep(ob,body,[[p+side*w+t*(dir*cos(a)-Z*sin(a)) for w,t in
                    ((-width,-depth),(width,-depth),(width,-depth-.006),(-width,-depth-.006))]
                   for p,a in centers])
column=[(base+Z*h+dir*f,radians(a)) for h,f,a in [(.071,0,0),(.204,0,0),(.297,0,4),(.362,.016,14),(.429,.046,23)]]
channel(az,column,.084,.099)
for s in (-1,1):
    tube(az,body,base+side*s*.091-dir*.069+Z*.10,hinge+side*s*.091-dir*.074,.008)
    box(az,black,base+side*s*.09-dir*.023+Z*.226,(.004,.091,.185),rot(Z,-pi/4),.001)
    label(az,'BERCO',base+side*s*.093-dir*.025+Z*.23,Z,-s*dir,.047,white,.22)
arc=[(hinge+dir*f+Z*h,radians(a)) for f,h,a in [(-.014,-.034,20),(0,0,24),(.023,.046,30),(.058,.096,40),(.11,.149,45),(.198,.237,45)]]
channel(hood,arc,.095,.105)
mouth=arc[-1][0]
for s in (-1,1):
    cyl(hood,steel,hinge+side*s*.103,side,.028,.014)
    bolt(hood,hinge+side*s*.112,side*s,.014,brass)
    a=base+Z*.244+side*s*.102-dir*.064
    b=hinge+side*s*.109+Z*.076+dir*.003
    tube(az,cast,a,a.lerp(b,.61),.012)
    tube(hood,zinc,a.lerp(b,.59),b,.006)
    bolt(az,a,side*s,.009)
    bolt(hood,b,side*s,.009)
tube(hood,steel,mouth-side*.098-(dir-Z).normalized()*.105,mouth+side*.098-(dir-Z).normalized()*.105,.005)
outlet=pivot('OUTLET',mouth,hood)
pivot('OUTLET_AIM',mouth+(dir+Z).normalized()*.1,outlet)
# Ground scraper is at z=0, root attachment at z=.212.
issue()
from berco_engine import build_engine
build_engine(engine)
bpy.context.view_layer.update()
for ob in scene.objects:
    if ob.type=='MESH':
        if ob.data.validate(): raise RuntimeError('Invalid mesh '+ob.name)
        if not ob.data.uv_layers: ob.data.uv_layers.new()
# Check moving meshes against the fixed housing at 10 degree intervals.
# These pivots and case pieces are direct children with neutral bind axes.
def check_clearance():
    from mathutils.bvhtree import BVHTree
    def tree(parent,transform):
        vertices,faces=[],[]
        for piece in parent.children:
            if piece.type!='MESH':continue
            offset=len(vertices)
            mat=transform @ piece.matrix_local
            vertices.extend(mat @ v.co for v in piece.data.vertices)
            faces.extend([offset+i for i in face.vertices] for face in piece.data.polygons)
        return BVHTree.FromPolygons(vertices,faces)
    case=tree(root,root.matrix_world)
    for name,axis in [('AUGER_L','X'),('AUGER_R','X'),('IMPELLER','Y')]:
        part=scene.objects['BRC_'+name]
        for deg in range(0,360,10):
            moving=tree(part,part.matrix_world @ Matrix.Rotation(radians(deg),4,axis))
            if case.overlap(moving):
                raise RuntimeError(f'{part.name} intersects casing at {deg} degrees')
    print('Berco: rotor clearance OK at 36 angles each')

check_clearance()
bpy.ops.wm.save_as_mainfile(filepath=str(out/'berco48.blend'),compress=True)
bpy.ops.export_scene.gltf(filepath=str(out/'berco48.glb'),export_format='GLB',
                          export_extras=True,export_animations=False,export_yup=True)
print('Berco',len(scene.objects),'objects',sum(len(f.vertices)-2 for ob in scene.objects if ob.type=='MESH' for f in ob.data.polygons),'triangles')

# Store the editable master alongside the exported GLB. StageVehicle only
# materializes the latter. No Blender installation is needed to play.
from zipfile import ZipFile, ZIP_LZMA
with ZipFile(out/'BERCO-48-GX390.zip','w',compression=ZIP_LZMA) as package:
    for name in ('berco48.glb','berco48.blend'):
        package.write(out/name,name)
