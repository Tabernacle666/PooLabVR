"""OASIS TRX300FW 1994. Blender 4.3+, original parametric reconstruction.
Run: blender -b -t 8 -P Fabriquer.py -- --out /path/to/output
Metres. Blender X right,Y forward,Z up; glTF X right,Y up,-Z forward.
"""
import bpy, math, sys, os, json, argparse
from pathlib import Path
from mathutils import Vector, Matrix, Quaternion
from math import sin,cos,pi
parser=argparse.ArgumentParser()
parser.add_argument('--out',default=str(Path(__file__).parent))
parser.add_argument('--no-render',action='store_true')
args=parser.parse_args(sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else [])
OUT=Path(args.out); OUT.mkdir(parents=True,exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene
scene.unit_settings.system='METRIC';scene.unit_settings.length_unit='METERS'
scene.render.fps=30
def coll(n):
    c=bpy.data.collections.new(n); scene.collection.children.link(c); return c
ASSET=coll('TRX300FW · VEHICULE'); STUDIO=coll('Studio · non exporté')
active=ASSET
def relocate(o):
    for c in list(o.users_collection): c.objects.unlink(o)
    active.objects.link(o); return o
def attach(o,p):
    if p:
        m=o.matrix_world.copy(); o.parent=p; o.matrix_world=m
    return o
def use(o,m):
    if m: o.data.materials.append(m)
    return o
def shade(o):
    if o.type=='MESH':
        for p in o.data.polygons:p.use_smooth=True
    return o
def mat(n,c,metal=0,rough=.45,grain=0,coat=0):
    m=bpy.data.materials.new(n);m.diffuse_color=(*c,1);m.use_nodes=True
    bs=m.node_tree.nodes.get('Principled BSDF')
    bs.inputs['Base Color'].default_value=(*c,1); bs.inputs['Metallic'].default_value=metal;bs.inputs['Roughness'].default_value=rough
    bs.inputs['Coat Weight'].default_value=coat
    if grain:
        nodes=m.node_tree.nodes; noise=nodes.new('ShaderNodeTexNoise');noise.inputs['Scale'].default_value=grain;noise.inputs['Detail'].default_value=2.
        tex=nodes.new('ShaderNodeTexCoord');m.node_tree.links.new(tex.outputs['Generated'],noise.inputs['Vector'])
        bump=nodes.new('ShaderNodeBump');bump.inputs['Strength'].default_value=.22;bump.inputs['Distance'].default_value=.0007
        m.node_tree.links.new(noise.outputs['Fac'],bump.inputs['Height']);m.node_tree.links.new(bump.outputs['Normal'],bs.inputs['Normal'])
    return m
red=mat('Rouge plastique Honda · grain HDPE',(.52,.014,.012),rough=.34,grain=250,coat=.14)
redDark=mat('Rouge sombre dessous',(.29,.012,.009),rough=.63)
seatm=mat('Vinyle gris anthracite',(.045,.054,.06),rough=.61,grain=340)
edge=mat('Jupe PE noire',(.026,.028,.031),rough=.58,grain=250)
rubber=mat('OHTSU · gomme flanc',(.028,.031,.032),rough=.79,grain=290)
lugmat=mat('OHTSU · pavés de traction',(.034,.039,.041),rough=.72,grain=350)
emboss=mat('Caoutchouc lettrage moulé',(.054,.058,.057),rough=.76)
frame=mat('Acier peint noir satiné',(.028,.032,.037),.62,.32)
steel=mat('Acier usiné',(.39,.43,.45),.83,.27); rim=mat('Jante acier argent peint',(.47,.48,.48),.57,.36)
cast=mat('Carter aluminium coulé',(.29,.32,.34),.72,.44,grain=195)
darkmetal=mat('Acier phosphaté',(.085,.092,.10),.77,.47)
chrome=mat('Acier chromé',(.71,.74,.77),.95,.18)
silver=mat('Inscription claire',(.86,.87,.84),.12,.34)
white=mat('Décalque blanc cassé',(.91,.91,.85),0,.38)
gold=mat('Décalque or',(.9,.53,.105),.08,.43)
black=mat('Gaine & boutons',(.015,.019,.023),0,.66)
lens=mat('Verre feux · diffusion striée',(.72,.77,.74),.05,.22,coat=.5)
def lightmat(n,c):
    m=mat(n,c,0,.22,coat=.45); b=m.node_tree.nodes.get('Principled BSDF');b.inputs['Emission Color'].default_value=(*c,1); b.inputs['Emission Strength'].default_value=0;return m
neutral=lightmat('TRX_N_GREEN',(.018,.51,.07)); reverse=lightmat('TRX_R_RED',(.72,.018,.014)); oil=lightmat('TRX_OIL_RED',(.75,.06,.014))
head=lightmat('TRX_HEAD_FILAMENT',(.48,.44,.36));tail=lightmat('TRX_TAIL_RED',(.59,.015,.009))
bladepaint=mat('Gratte acier jaune industriel',(.78,.41,.018),.25,.39,grain=180,coat=.15)
bladeedge=mat('Gratte tranchant acier nu',(.31,.34,.36),.90,.36)
wire=mat('Câble acier galvanisé',(.31,.34,.35),.88,.31)
def empty(n,p=(0,0,0),parent=None):
    o=bpy.data.objects.new(n,None);active.objects.link(o);o.location=p;o.empty_display_size=.045
    bpy.context.view_layer.update(); return attach(o,parent)
def mesh(n,v,f,m,parent=None,smooth=True):
    me=bpy.data.meshes.new(n);me.from_pydata(v,[],f);me.update();o=bpy.data.objects.new(n,me);active.objects.link(o);use(o,m)
    if smooth:shade(o)
    return attach(o,parent)
def bevel(o,w=.004,seg=3):
    mod=o.modifiers.new('Rayon de fabrication','BEVEL');mod.width=w;mod.segments=seg
    mod=o.modifiers.new('Normales pondérées','WEIGHTED_NORMAL');mod.keep_sharp=True;return o
def cube(n,p,dim,m,parent=None,b=.006,rot=None):
    # mesh dimensions baked, never nonuniform object scaling of control node
    dx,dy,dz=[a/2 for a in dim]
    v=[(x*dx,y*dy,z*dz) for z in [-1,1] for y in [-1,1] for x in [-1,1]]
    f=[(0,2,3,1),(4,5,7,6),(0,1,5,4),(2,6,7,3),(0,4,6,2),(1,3,7,5)]
    o=mesh(n,v,f,m,None,False);o.location=p
    if rot:o.rotation_euler=rot
    bpy.context.view_layer.update()
    if b:bevel(o,min(b,min(dim)*.45))
    return attach(o,parent)
def cylinder(n,a,b,r,m,parent=None,segments=32,r2=None):
    a,b=Vector(a),Vector(b);q=(b-a).to_track_quat('Z','Y');h=(b-a).length;r2=r if r2 is None else r2
    v=[(rr*cos(2*pi*i/segments),rr*sin(2*pi*i/segments),z) for z,rr in [(-h/2,r),(h/2,r2)] for i in range(segments)]
    f=[tuple(range(segments-1,-1,-1)),tuple(range(segments,2*segments))]
    f += [(i,(i+1)%segments,(i+1)%segments+segments,i+segments) for i in range(segments)]
    o=mesh(n,v,f,m,None);o.location=(a+b)*.5;o.rotation_mode='QUATERNION';o.rotation_quaternion=q
    bpy.context.view_layer.update();return attach(o,parent)
def catmull(points,res=7):
    p=[Vector(i) for i in points]; out=[]
    for i in range(len(p)-1):
        a=p[max(0,i-1)];b=p[i];c=p[i+1];d=p[min(len(p)-1,i+2)]
        for j in range(res):
            t=j/res;out.append(.5*((2*b)+(-a+c)*t+(2*a-5*b+4*c-d)*t*t+(-a+3*b-3*c+d)*t*t*t))
    out.append(p[-1]);return out
def tube(n,pts,r,m,parent=None,res=6,seg=12):
    p=catmull(pts,res) if res>1 else [Vector(i) for i in pts]
    vs=[];fs=[]
    for j,c in enumerate(p):
        t=(p[min(j+1,len(p)-1)]-p[max(j-1,0)]).normalized()
        ref=Vector((0,0,1)) if abs(t.z)<.95 else Vector((1,0,0))
        u=t.cross(ref).normalized();w=t.cross(u).normalized()
        for i in range(seg):vs.append(tuple(c+r*(cos(2*pi*i/seg)*u+sin(2*pi*i/seg)*w)))
    for j in range(len(p)-1):
        for i in range(seg):fs.append((j*seg+i,j*seg+(i+1)%seg,(j+1)*seg+(i+1)%seg,(j+1)*seg+i))
    fs += [tuple(reversed(range(seg))),tuple(range((len(p)-1)*seg,len(p)*seg))]
    return mesh(n,vs,fs,m,parent)
def loft(n,sections,m,parent=None,subdiv=2,loops=24,expo=.65):
    # sections (y, centre z, half width, half height), superellipse cross section.
    vs=[];fs=[]
    for y,z,w,h in sections:
        for k in range(loops):
            t=2*pi*k/loops; x=math.copysign(abs(cos(t))**expo,cos(t))*w; zz=math.copysign(abs(sin(t))**expo,sin(t))*h
            vs.append((x,y,z+zz))
    for j in range(len(sections)-1):
        for i in range(loops):fs.append((j*loops+i,j*loops+(i+1)%loops,(j+1)*loops+(i+1)%loops,(j+1)*loops+i))
    fs += [tuple(reversed(range(loops))),tuple(range((len(sections)-1)*loops,len(sections)*loops))]
    o=mesh(n,vs,fs,m,parent)
    if subdiv:
        mod=o.modifiers.new('Surface moulée','SUBSURF');mod.levels=subdiv;mod.render_levels=subdiv
    return o
def lathe(n,c,profile,m,parent=None,N=96):
    # axis X; axial displacement, radial distance. closed profile.
    vs=[];fs=[];cx,cy,cz=c
    for x,r in profile:
        vs += [(cx+x,cy+r*sin(2*pi*i/N),cz+r*cos(2*pi*i/N)) for i in range(N)]
    for j in range(len(profile)):
        for i in range(N):fs.append((j*N+i,j*N+(i+1)%N,((j+1)%len(profile))*N+(i+1)%N,((j+1)%len(profile))*N+i))
    return mesh(n,vs,fs,m,parent)
def bolt(n,p,axis,r=.008,parent=None,m=steel):
    a=Vector(p);b=a+Vector(axis).normalized()*.010
    return cylinder(n,a,b,r,m,parent,6)
fontpath='/usr/share/fonts/opentype/urw-base35/NimbusSans-BoldItalic.otf'
font=bpy.data.fonts.load(fontpath) if os.path.exists(fontpath) else None
def label(n,body,p,size,m,rot=(0,0,0),parent=None,depth=.00025,align='CENTER',bold=True):
    cu=bpy.data.curves.new(n,'FONT');cu.body=body;cu.size=size;cu.align_x=align;cu.align_y='CENTER';cu.extrude=depth;cu.resolution_u=5;cu.bevel_resolution=1
    if font and bold:cu.font=font
    o=bpy.data.objects.new(n,cu);active.objects.link(o);o.location=p;o.rotation_euler=rot;use(o,m)
    bpy.context.view_layer.objects.active=o;o.select_set(True);bpy.ops.object.convert(target='MESH');o=bpy.context.object;o.select_set(False)
    bpy.context.view_layer.update();return attach(o,parent)

root=empty('TRX_ROOT')
root['vehicle']='Honda TRX300FW FourTrax 300 4x4 1994';root['units']='m';root['stock_basis']='nominal dimensions from 61HC406'
chassis=empty('TRX_CHASSIS',parent=root)
# Double cradle welded tubes, crossmembers, upper subframe.
for s in [-1,1]:
    tube('Longeron berceau',[(s*.16,-.69,.38),(s*.19,-.31,.19),(s*.18,.16,.19),(s*.18,.49,.24),(s*.16,.70,.45),(s*.15,.73,.60)],.023,frame,chassis)
    tube('Rail supérieur',[(s*.17,-.78,.62),(s*.16,-.43,.66),(s*.135,.01,.65),(s*.13,.43,.68),(s*.22,.66,.56)],.023,frame,chassis)
    tube('Renfort triangulé',[(s*.18,-.46,.22),(s*.16,-.23,.63)],.019,frame,chassis)
    tube('Support colonne',[(s*.155,.53,.50),(0,.22,.80)],.020,frame,chassis)
    tube('Support repose-pied',[(s*.19,.14,.28),(s*.36,.14,.29),(s*.36,-.14,.29),(s*.20,-.14,.31)],.019,frame,chassis)
    cube('Plancher perforé', (s*.28,-.04,.302),(.21,.29,.026),darkmetal,chassis,.009)
    for j in range(12):
        cube('Dent repose-pied', (s*(.205+j*.013),.005,.325),(.007,.074,.017),steel,chassis,.002)
    tube('Barre latérale',[(s*.22,.26,.32),(s*.42,.17,.32),(s*.43,-.17,.32),(s*.24,-.3,.35)],.017,frame,chassis)
for y,z in [(-.65,.45),(-.32,.23),(.12,.24),(.52,.30),(.65,.52)]:
    cylinder('Traverse',( -.215,y,z),(.215,y,z),.023,frame,chassis)
cube('Plaque de protection dessous',(0,.0,.176),(.40,.61,.032),darkmetal,chassis,.008)
# engine: cranckcase, transmission, air cooling, cylinder set inclined 20 degrees forward
engine=empty('TRX_ENGINE', (0,.04,.34),chassis)
loft('Carter bas aluminium',[(-.24,.35,.10,.082),(-.17,.35,.18,.12),(.08,.35,.19,.14),(.23,.37,.14,.105),(.24,.38,.09,.07)],cast,engine,2,32,.67)
for s in [-1,1]:
    cylinder('Couvercle carter', (s*.15,-.04,.37),(s*.205,-.04,.37),.126,cast,engine,64)
    cylinder('Couvercle rond usiné',(s*.204,-.04,.37),(s*.229,-.04,.37),.103,steel,engine,64)
    for k in range(10):
        a=k*2*pi/10;bolt('Vis M6 carter',(s*.228,-.04+.105*cos(a),.37+.105*sin(a)),(s,0,0),.007,engine)
    cylinder('Bouchon carter',(s*.228,-.035,.376),(s*.243,-.035,.376),.022,darkmetal,engine,40)
axis=Vector((0,sin(math.radians(20)),cos(math.radians(20))))
base=Vector((0,.105,.405))
def eng_disc(n,z,dim,material):
    o=cube(n,base+axis*z,dim,material,engine,.006,rot=(-math.radians(20),0,0));return o
eng_disc('Bloc fonte',.077,(.168,.158,.145),cast)
for k in range(11):
    eng_disc('Ailette de cylindre',.017+k*.013,(.228-.0015*abs(k-6),.203,.005),cast)
eng_disc('Culasse',.19,(.209,.184,.067),cast)
for k in range(4):eng_disc('Ailettes culasse',.166+k*.016,(.245,.218,.005),cast)
eng_disc('Couvre culasse',.233,(.184,.17,.035),steel)
plug=base+axis*.224+Vector((-.086,-.007,.005))
cylinder('Bougie isolant',plug,plug+Vector((-.036,0,.027)),.011,white,engine,24)
tube('Fil haute tension',[plug+Vector((-.035,0,.025)),(-.13,.16,.70),(-.1,.28,.70),(-.085,.33,.60)],.005,black,engine)
# carb, airbox, snorkel
cylinder('Corps carburateur',(0,-.17,.535),(0,-.068,.55),.042,cast,engine,48)
cube('Cuve VE91A',(0,-.118,.492),(.082,.084,.044),cast,engine,.01)
tube('Admission',[(0,-.055,.565),(0,-.025,.59),(0,.108,.59)],.029,black,engine)
cube('Boîte à air',(0,-.30,.55),(.24,.25,.17),edge,chassis,.027)
tube('Manchon admission',[(0,-.17,.55),(0,-.21,.55),(0,-.25,.55)],.042,black,chassis)
# actual header line, explicitly reconstructed not measured on physical stock
header_pts=[(.063,.225,.565),(.125,.29,.554),(.17,.32,.48),(.20,.225,.40),(.22,.065,.402),(.23,-.12,.45),(.24,-.34,.51),(.24,-.45,.55)]
tube('Collecteur échappement',header_pts,.018,darkmetal,chassis,10,28)
tube('Tube raccord échappement',[(.24,-.45,.55),(.246,-.51,.55),(.25,-.55,.55)],.019,steel,chassis,5,24)
cylinder('Silencieux cylindre',(.25,-.52,.55),(.25,-.88,.552),.064,darkmetal,chassis,64)
cylinder('Embout sortie',(.25,-.88,.552),(.25,-.921,.552),.026,steel,chassis,48)
cylinder('Ouverture sortie',(.25,-.921,.552),(.25,-.924,.552),.017,black,chassis,48)
cube('Pare-chaleur',(.306,-.663,.58),(.015,.31,.089),frame,chassis,.012)
for j in range(6):cube('Fente pare-chaleur',(.316,-.78+.041*j,.58),(.004,.025,.008),darkmetal,chassis,.001)
exhaust=empty('TRX_AUDIO_EXHAUST',(.25,-.924,.552),chassis)
intake=empty('TRX_AUDIO_INTAKE',(0,-.24,.64),chassis)
block=empty('TRX_AUDIO_BLOCK',(0,.11,.52),chassis)
# center tank and molded side cover; contours reference 1993-95 body
loft('Réservoir/habillage central',[(.53,.696,.115,.032),(.48,.72,.16,.075),(.32,.742,.184,.115),(.12,.723,.187,.124),(-.06,.691,.163,.109),(-.19,.681,.143,.052)],red,chassis,2,32,.72)
# fuel cap on own threaded neck, geometric ribs
cap=empty('TRX_FUEL_CAP',(0,.245,.870),chassis)
cylinder('Goulot',(0,.245,.815),(0,.245,.858),.034,black,chassis,48)
cylinder('Bouchon',(0,.245,.85),(0,.245,.884),.043,black,cap,64)
for k in range(18):
    a=2*pi*k/18;cube('Cannelure bouchon',(.043*cos(a),.245+.043*sin(a),.868),(.008,.007,.022),black,cap,.002,rot=(0,0,a))
tube('Mise à l’air',[(0,.245,.884),(0,.245,.902),(.015,.30,.898),(.06,.38,.843)],.004,black,cap)
# sculpted front cowl and central rear shell
loft('Capot avant central',[(.22,.70,.12,.075),(.38,.72,.185,.095),(.57,.72,.235,.082),(.76,.702,.24,.095),(.86,.669,.205,.086),(.91,.64,.18,.045)],red,chassis,2,32,.55)
loft('Coque arrière centrale',[(-.18,.641,.165,.065),(-.33,.65,.205,.075),(-.56,.655,.26,.066),(-.76,.65,.29,.06),(-.88,.627,.27,.055),(-.94,.60,.238,.025)],red,chassis,2,32,.53)
# Fender shell construction: rounded, contoured mudguard on each side; individual molded thickness.
def fender(n,s,rows):
    # y, inner x, outer x, inner z, crown z, tip z. Interpolate longitudinal.
    rs=catmull([Vector(r[:3]) for r in rows],7)
    zs=catmull([Vector(r[3:]) for r in rows],7)
    N=24; v=[];f=[]
    for (y,xi,xo),(zi,zc,ze) in zip(rs,zs):
        for k in range(N+1):
            t=k/N
            x=xi+(xo-xi)*t
            z=zi*(1-t)+ze*t + (zc-(zi+ze)*.5)*sin(pi*t)
            v.append((s*x,y,z))
    for j in range(len(rs)-1):
        for k in range(N):
            a=j*(N+1)+k;face=(a,a+1,a+N+2,a+N+1);f.append(face if s==1 else face[::-1])
    o=mesh(n,v,f,red,chassis);mod=o.modifiers.new('Epaisseur HDPE 4mm','SOLIDIFY');mod.thickness=.004
    bevel(o,.002,2)
    # outer rolled underside bead follows lip
    tube(n+' · bord moulé',[(s*xo,y,ze-.002) for y,xi,xo,zi,zc,ze in rows],.0048,red,chassis,7,10)
    return o
front_rows=[(.10,.16,.28,.54,.56,.48),(.21,.16,.40,.62,.65,.56),(.34,.18,.50,.69,.72,.65),(.49,.18,.544,.735,.76,.699),(.65,.18,.546,.741,.765,.70),(.77,.18,.529,.70,.736,.675),(.86,.19,.47,.675,.704,.62),(.92,.18,.36,.63,.65,.56)]
rear_rows=[(-.93,.21,.36,.61,.66,.55),(-.88,.23,.49,.65,.70,.60),(-.77,.21,.544,.69,.746,.66),(-.64,.185,.549,.704,.765,.70),(-.49,.17,.544,.71,.75,.684),(-.36,.16,.50,.665,.71,.63),(-.23,.16,.40,.61,.63,.54),(-.12,.17,.28,.57,.58,.47)]
for s in [-1,1]:
    fender('Aile avant '+str(s),s,front_rows);fender('Aile arrière '+str(s),s,rear_rows)
    # lower side panels with curved inset decal surface 
    v=[(s*.15,-.45,.647),(s*.19,-.13,.68),(s*.192,.14,.664),(s*.206,.25,.583),(s*.193,.16,.495),(s*.19,-.23,.505),(s*.184,-.43,.57)]
    o=mesh('Cache latéral '+str(s),v,[tuple(range(len(v))) if s>0 else tuple(reversed(range(len(v))))],red,chassis,False);m=o.modifiers.new('Épaisseur','SOLIDIFY');m.thickness=.006;bevel(o,.010,4)
    r=(pi/2,0,pi/2 if s>0 else -pi/2)
    # text plane local x along world y for right. 
    label('HONDA latéral '+str(s),'HONDA',(s*.202,-.015,.649),.027,white,r,chassis)
    label('FourTrax '+str(s),'FourTrax',(s*.204,-.025,.609),.036,white,r,chassis)
    label('300 '+str(s),'300',(s*.207,-.045,.569),.036,gold,r,chassis)
    label('4x4 '+str(s),'4×4',(s*.207,-.047,.536),.026,white,r,chassis)
    # black mud flaps behind front wheels and ahead rear wheels
    cube('Bavette avant',(s*.404,.26,.49),(.25,.013,.16),edge,chassis,.012,rot=(.19,0,0))
    cube('Bavette arrière',(s*.399,-.25,.49),(.25,.014,.14),edge,chassis,.012,rot=(-.16,0,0))
# seat from stock envelope, tapered front; separate removable node
seat=empty('TRX_SEAT_RELEASE',(0,-.40,.69),chassis)
loft('Selle mousse vinyle',[(-.74,.725,.127,.033),(-.68,.738,.162,.052),(-.51,.735,.166,.055),(-.27,.731,.145,.051),(-.10,.727,.109,.046),(.01,.722,.083,.033)],seatm,seat,2,40,.59)
for s in [-1,1]:
    tube('Couture vinyle',[(s*.116,-.735,.721),(s*.155,-.63,.736),(s*.159,-.50,.732),(s*.143,-.27,.731),(s*.101,-.10,.728),(s*.074,0,.723)],.0018,edge,seat,9,8)
# racks, front lower brush guard and rear bumper
def rack(n,y0,y1,width,z,parent):
    x=width/2
    tube(n+' contour',[(-x+.055,y0,z),(-x,y0+.04,z),(-x,y1-.05,z),(-x+.055,y1,z),(x-.055,y1,z),(x,y1-.05,z),(x,y0+.05,z),(x-.055,y0,z),(-x+.055,y0,z)],.0125,frame,parent,6,16)
    for i in range(5):
        y=y0+.035+i*(y1-y0-.07)/4
        cylinder(n+' barre',(-x+.012,y,z),(x-.012,y,z),.0085,frame,parent,16)
    for x2 in [-x*.63,0,x*.63]:
        cylinder(n+' longeron',(x2,y0+.02,z+.002),(x2,y1-.02,z+.002),.009,frame,parent,16)
    for s in [-1,1]:
        tube(n+' fixation',[(s*x*.76,y0+.075,z),(s*x*.77,y0+.075,z-.078),(s*x*.52,y0+.11,z-.126)],.012,frame,parent,6,14)
        tube(n+' fixation',[(s*x*.76,y1-.07,z),(s*x*.76,y1-.07,z-.09),(s*x*.49,y1-.13,z-.12)],.012,frame,parent,6,14)
rack('Porte-bagage avant',.38,.89,.72,.834,chassis)
rack('Porte-bagage arrière',-.905,-.51,.81,.816,chassis)
tube('Garde avant', [(-.28,.78,.46),(-.33,.89,.48),(-.29,.942,.53),(.29,.942,.53),(.33,.89,.48),(.28,.78,.46)],.017,frame,chassis,6,18)
tube('Traverse pare-choc', [(-.28,.875,.62),(-.27,.927,.61),(.27,.927,.61),(.28,.875,.62)],.015,frame,chassis,5,16)
tube('Pare-choc arrière',[(-.31,-.82,.44),(-.29,-.931,.46),(.29,-.931,.46),(.31,-.82,.44)],.018,frame,chassis,7,16)
# lamps, faceted reflector details and separate lenses/filaments for runtime
for s in [-1,1]:
    x=s*.161
    cube('Boîtier phare',(x,.845,.646),(.237,.115,.137),edge,chassis,.018)
    cube('Réflecteur phare '+str(s),(x,.899,.646),(.204,.012,.107),chrome,chassis,.010)
    cube('TRX_HEAD_LENS_'+str(s),(x,.909,.646),(.202,.019,.105),lens,chassis,.010)
    cube('TRX_HEAD_FILAMENT_'+str(s),(x,.920,.646),(.173,.0018,.076),head,chassis,.005)
    for j in range(15):cube('Strie optique',(x-.09+j*.0128,.922,.646),(.0017,.003,.092),lens,chassis,.00045)
    for j in range(4):cube('Prisme horizontal',(x,.923,.610+j*.024),(.192,.0025,.0016),lens,chassis,.0005)
    for xx in [x-.107,x+.107]:bolt('Vis optique',(xx,.910,.65),(0,1,0),.004,chassis)
cube('Calandre noire',(0,.908,.524),(.385,.019,.103),edge,chassis,.009)
for j in range(10):cube('Lamelle calandre',(-.177+j*.039,.92,.524),(.011,.016,.086),darkmetal,chassis,.002)
cube('Feu arrière boîtier',(0,-.907,.636),(.191,.063,.086),black,chassis,.012)
cube('TRX_TAIL_LENS',(0,-.947,.636),(.167,.024,.071),tail,chassis,.010)
for j in range(14):cube('Strie feu arrière',(-.077+j*.012,-.960,.636),(.002,.004,.064),tail,chassis,.0005)
# Rear swingarm, axle, final drive, front differential, tie rods and coil-spring shocks
rearax=empty('TRX_REAR_SWINGARM',(0,-.24,.32),chassis)
for s in [-1,1]:
    tube('Bras oscillant arrière',[(s*.145,-.23,.32),(s*.20,-.55,.30),(s*.19,-.619,.3048)],.031,frame,rearax,5,16)
cylinder('Essieu arrière',(-.445,-.619,.3048),(.445,-.619,.3048),.026,steel,rearax,32)
cube('Pont arrière',(0,-.619,.31),(.19,.20,.17),cast,rearax,.04)
cylinder('Arbre transmission arrière',(0,-.18,.32),(0,-.55,.31),.033,darkmetal,rearax,32)
cube('Différentiel avant',(0,.60,.293),(.20,.163,.15),cast,chassis,.038)
cylinder('Arbre transmission avant',(0,.23,.31),(0,.57,.29),.022,darkmetal,chassis)
def shock(n,a,b,parent):
    a,b=Vector(a),Vector(b);v=(b-a).normalized();cylinder(n+' cylindre',a,a+(b-a)*.64,.026,cast,parent,32)
    cylinder(n+' tige',a+(b-a)*.52,b,.010,chrome,parent,32)
    ref=Vector((1,0,0));u=v.cross(ref).normalized();w=v.cross(u).normalized();pts=[]
    for j in range(241):
        t=j/240;pts.append(a+(b-a)*(.13+.75*t)+.037*(u*cos(t*2*pi*7)+w*sin(t*2*pi*7)))
    tube(n+' ressort',pts,.0055,frame,parent,1,10)
    for t in [.12,.89]:
        c=a+(b-a)*t;cylinder(n+' coupelle',c-v*.006,c+v*.006,.044,darkmetal,parent,32)
shock('Amortisseur arrière',(0,-.55,.32),(0,-.22,.65),chassis)
# Wheels: 23/24 inch max tread, exact nominal section width and 11 inch rim diameter.
# Ohtsu tread geometry reconstruction; independently parametric front/rear, not shared scale.
frontR=23*.0254/2;rearR=24*.0254/2
frontW=8*.0254;rearW=9*.0254
WHEELS=[]
def tire(n,c,s,r,w,p,front):
    pivot=empty(n,c,p);WHEELS.append(pivot)
    pivot['diameter_m']=r*2;pivot['section_width_m']=w;pivot['rim_diameter_m']=.2794
    half=w/2; bead=.1397; tread=r-.020
    pr=[(-half*.68,bead),(-half*.87,bead+.019),(-half*.99,bead+.049),(-half,tread-.043),(-half*.92,tread-.017),(-half*.68,tread-.003),(-half*.38,tread),(0,tread+.001),(half*.38,tread),(half*.68,tread-.003),(half*.92,tread-.017),(half,tread-.043),(half*.99,bead+.049),(half*.87,bead+.019),(half*.68,bead),(half*.54,bead-.004),(-half*.54,bead-.004)]
    tirebody=lathe(n+'_CARCASS',c,pr,rubber,pivot,128)
    # Five staggered rows of discrete angular molded blocks. No alpha or displacement.
    vs=[];fs=[]
    nrow=30 if front else 25
    def block_at(ax,theta,L,B,lean,rad,h):
        # clipped polygon, tangent-direction pitch, leaning toward center for chevron
        poly=([(-.39,-.5),(.34,-.5),(.5,-.24),(.5,.30),(.32,.5),(-.34,.5),(-.5,.25),(-.5,-.28)] if front else [(-.46,-.50),(.29,-.50),(.5,-.30),(.5,.22),(.39,.50),(-.27,.50),(-.5,.22),(-.5,-.23)])
        it=len(vs)
        for q,shrink in [(0,1),(.75,1),(1,.80)]:
            for xx,yy in poly:
                xx*=B*shrink;yy*=L*shrink
                x=ax+xx;phi=theta+(yy+lean*xx)/r
                rr=rad+h*q
                vs.append((c[0]+x,c[1]+rr*sin(phi),c[2]+rr*cos(phi)))
        for j in range(2):
            for k in range(8):fs.append((it+j*8+k,it+j*8+(k+1)%8,it+(j+1)*8+(k+1)%8,it+(j+1)*8+k))
        fs.append(tuple(it+16+k for k in range(8)));fs.append(tuple(it+7-k for k in range(8)))
    for i in range(nrow):
        t=2*pi*i/nrow
        for row in [-2,-1,0,1,2]:
            ax=row*half*.38
            phi=t + (0 if row==0 else abs(row)*.45)*2*pi/nrow+(.13*2*pi/nrow if row>0 else 0)
            rad=tread-(.008 if abs(row)==2 else 0)
            ht=r-rad-(.006 if abs(row)==2 else 0)
            B=half*(.34 if row else .37)
            L=(2*pi*r/nrow)*(.52 if abs(row)==2 else (.58 if front else .73))
            block_at(ax,phi,L,B,((-1 if row<0 else 1)*(.44 if front else .84) if row else .18),rad-.002,ht+.002)
    lugs=mesh(n+'_TREAD_BLOCKS',vs,fs,lugmat,pivot,False)
    # pressed steel rim, bead flange and dish (visible inner/outside), actual 11" bead OD
    rw=(6.5 if front else 7.5)*.0254/2
    prof=[(-rw,.137),(-rw,.148),(-rw+.006,.148),(-rw+.009,.133),(-rw+.018,.125),(rw-.018,.125),(rw-.009,.133),(rw-.006,.148),(rw,.148),(rw,.137),(rw-.012,.117),(-rw+.012,.117)]
    lathe(n+'_RIM',c,prof,rim,pivot,96)
    surface=c[0]+s*(rw-.015)
    cylinder(n+'_DISC',(surface-s*.017,c[1],c[2]),(surface,c[1],c[2]),.117,rim,pivot,64)
    cylinder(n+'_HUB',(surface,c[1],c[2]),(surface+s*.026,c[1],c[2]),.051,cast,pivot,48)
    # separable center cap/cabochon; four nuts around PCD
    cc=empty(n+'_CAP',(surface+s*.029,c[1],c[2]),pivot)
    cylinder(n+'_CENTER_CAP',(surface+s*.022,c[1],c[2]),(surface+s*.039,c[1],c[2]),.034,edge,cc,48)
    for k in range(4):
        a=2*pi*k/4+pi/4;yy=c[1]+.066*sin(a);zz=c[2]+.066*cos(a)
        cylinder(n+'_WASHER',(surface,yy,zz),(surface+s*.004,yy,zz),.013,steel,pivot,24)
        bolt(n+'_LUG_NUT',(surface+s*.004,yy,zz),(s,0,0),.010,pivot)
    cylinder(n+'_VALVE',(surface,c[1]+.10,c[2]-.035),(surface+s*.02,c[1]+.10,c[2]-.035),.004,black,pivot,12)
    # sidewall text follows outer arc; raised black mold characters
    def arc_text(word,start,rr,sz):
        for j,ch in enumerate(word):
            if ch==' ':continue
            a=start+j*.092*s
            # local text x direction tangential; +z of text points outward
            tangent=Vector((0,cos(a),-sin(a)))*s
            up=Vector((0,sin(a),cos(a)))
            normal=tangent.cross(up)
            rot=Matrix((tangent,up,normal)).transposed().to_euler()
            label(n+' SIDE '+str(start)+' '+str(j),ch,(c[0]+s*((half+.00025)),c[1]+rr*sin(a),c[2]+rr*cos(a)),sz,emboss,rot,pivot,.00045,bold=True)
    arc_text('OHTSU',-.24*s,.218,.020)
    arc_text('23X8-11' if front else '24X9-11',2.76 if s>0 else 3.52,.218,.014)
    arc_text('AT504' if front else 'AT502',1.18*s,.218,.012)
    return pivot
for s,name in [(-1,'L'),(1,'R')]:
    x=s*.4200; y=.619; z=frontR
    susp=empty('TRX_SUSP_F'+name,(x,y,z),chassis)
    steer=empty('TRX_STEER_F'+name,(x,y,z),susp)
    for h in [.245,.385]:
        for dy in [-.16,.15]:
            tube('Triangle avant '+name,[(s*.135,y+dy,h),(s*.29,y+dy*.53,h-.008),(x,y,z+(h-.315)*.47)],.015,frame,chassis,5,12)
    tube('Cardan avant '+name,[(s*.075,.60,.293),(s*.23,.614,.293),(x,.619,z)],.018,steel,chassis,4,18)
    for a in [s*.14,s*.36]:
        for j in range(6):cylinder('Soufflet cardan',(a+s*j*.006,.617,z),(a+s*(j+.55)*.006,.617,z),.030,black,chassis,24)
    shock('Amortisseur avant '+name,(s*.325,.605,.32),(s*.17,.565,.663),chassis)
    cylinder('Biellette direction '+name,(s*.085,.51,.36),(x,.565,.32),.008,steel,chassis,16)
    tire('TRX_WHEEL_F'+name,(x,y,z),s,frontR,frontW,steer,True)
    tire('TRX_WHEEL_R'+name,(s*.4200,-.619,rearR),s,rearR,rearW,rearax,False)
# handlebar, steering column, rider controls, lights
steerbar=empty('TRX_HANDLEBAR',(0,.34,.77),chassis)
cylinder('Colonne direction',(0,.51,.384),(0,.34,.86),.023,steel,chassis,32)
tube('Guidon acier chromé',[(-.405,.193,1.047),(-.315,.215,1.047),(-.206,.261,.968),(-.126,.302,.916),(0,.305,.907),(.126,.302,.916),(.206,.261,.968),(.315,.215,1.047),(.405,.193,1.047)],.0115,chrome,steerbar,7,24)
for s,name in [(-1,'L'),(1,'R')]:
    a=Vector((s*.309,.217,1.046));b=Vector((s*.413,.190,1.046))
    cylinder('Poignée '+name,a,b,.018,black,steerbar,40)
    for j in range(18):
        p=a+(b-a)*(j/18);q=a+(b-a)*((j+.55)/18)
        cylinder('Nervure poignée',p,q,.019,edge,steerbar,24)
    cube('Bloc commandes '+name,(s*.278,.226,1.037),(.055,.057,.05),edge,steerbar,.008)
    lever=empty('TRX_BRAKE_'+name,(s*.279,.252,1.044),steerbar)
    tube('Levier frein '+name,[(s*.279,.252,1.044),(s*.325,.276,1.043),(s*.374,.29,1.04),(s*.412,.267,1.037)],.007,steel,lever,6,16)
    empty('TRX_GRIP_'+name,tuple((a+b)/2),steerbar)
    tube('Gaine frein',[(s*.275,.25,1.03),(s*.201,.34,.98),(s*.11,.40,.88),(s*.09,.55,.70)],.004,black,steerbar,7,12)
th=empty('TRX_THUMB_THROTTLE',(.277,.195,1.025),steerbar)
cube('Gâchette pouce',(.294,.166,1.009),(.040,.043,.018),edge,th,.004,rot=(.35,0,0))
shift=empty('TRX_SHIFT',(-.213,.09,.326),chassis)
tube('Pédale vitesse',[(-.21,.09,.326),(-.26,.16,.314),(-.295,.19,.314)],.009,steel,shift,6,16)
cylinder('Caoutchouc sélecteur',(-.295,.19,.314),(-.343,.19,.314),.012,black,shift)
brakepedal=empty('TRX_REAR_BRAKE_PEDAL',(.22,.04,.33),chassis)
tube('Pédale frein arrière',[(.22,.04,.33),(.28,.14,.34),(.34,.15,.34)],.011,steel,brakepedal,5,16)
cube('Surface pédale',(.34,.15,.352),(.07,.046,.012),steel,brakepedal,.004)
# black dash cover, three stock pilot lights (no unverified analog gauge).
cube('Boîtier tableau',(0,.313,.93),(.225,.152,.071),edge,steerbar,.021,rot=(-.10,0,0))
for x,n,ma,txt in [(-.061,'NEUTRAL',neutral,'N'),(0,'REVERSE',reverse,'R'),(.061,'OIL',oil,'OIL')]:
    cylinder('TRX_'+n+'_BEZEL',(x,.306,.964),(x,.306,.970),.014,black,steerbar,32)
    cylinder('TRX_'+n+'_LENS',(x,.306,.970),(x,.306,.976),.011,ma,steerbar,48)
    label('Label '+n,txt,(x,.277,.978),.016,white,(-.10,0,0),steerbar,.0002)
ign=empty('TRX_IGNITION',(0,.391,.933),steerbar)
cylinder('Contact clé',(0,.391,.94),(0,.391,.952),.015,steel,ign,40)
cube('Clé de contact',(0,.391,.957),(.025,.007,.019),black,ign,.003)
# separate on/off switch and choke
cube('Commodo éclairage',(-.28,.211,1.066),(.032,.024,.011),black,steerbar,.002)
label('Commodo éclairage label','HI  LO',(-.28,.237,1.065),.009,white,(0,0,0),steerbar,.00015)
empty('TRX_RIDER_SEAT',(0,-.34,.780),chassis)
# rear receiver / recovery point
cube('Plat attelage',(0,-.88,.25),(.13,.17,.022),darkmetal,chassis,.005)
cylinder('Boule attelage',(0,-.94,.258),(0,-.94,.289),.020,chrome,chassis,32)
empty('TRX_TOW_REAR',(0,-.94,.278),chassis)
# winch mount and coaxial spool. A period-compatible generic add-on design.
winch=empty('TRX_WINCH', (0,.84,.405),chassis)
cube('Platine treuil',(0,.84,.383),(.385,.21,.026),darkmetal,winch,.005)
cube('Boîtier réducteur',(-.153,.849,.445),(.115,.124,.126),darkmetal,winch,.016)
cylinder('Moteur électrique treuil',(.102,.845,.447),(.249,.845,.447),.064,frame,winch,48)
for s in [-1,1]:
    cube('Flasque du treuil',(s*.103,.849,.447),(.026,.137,.14),cast,winch,.009)
spool=empty('TRX_WINCH_DRUM',(0,.849,.447),winch)
cylinder('Tambour',(-.091,.849,.447),(.091,.849,.447),.035,steel,spool,48)
for i in range(36):
    x=-.086+.172*i/35
    pts=[(x,.849+.042*cos(2*pi*k/48),.447+.042*sin(2*pi*k/48)) for k in range(49)]
    tube('Enroulement câble',pts,.00215,wire,spool,1,8)
cube('Guide-câble cadre',(0,.951,.439),(.237,.033,.091),darkmetal,winch,.009)
for z in [.414,.464]:cylinder('Rouleau horizontal',(-.093,.979,z),(.093,.979,z),.011,chrome,winch,32)
for s in [-1,1]:cylinder('Rouleau vertical',(s*.093,.979,.407),(s*.093,.979,.474),.012,chrome,winch,32)
fair=empty('TRX_WINCH_FAIRLEAD',(0,.99,.439),winch)
sw=empty('TRX_WINCH_TOGGLE',(-.255,.175,1.021),steerbar)
cube('Boîtier inverseur treuil',(-.255,.175,1.021),(.041,.042,.027),edge,steerbar,.004)
cube('Inverseur montée descente',(-.255,.174,1.043),(.030,.028,.013),darkmetal,sw,.003)
label('Flèche treuil UP','UP',(-.255,.183,1.051),.009,white,(0,0,0),sw,.0001)
label('Flèche treuil DN','DN',(-.255,.166,1.051),.009,white,(0,0,0),sw,.0001)
# removable plow: lift pivot on belly plate, yaw joint and trip hinge, 48" blade.
mount=empty('TRX_PLOW_MOUNT',(0,.30,.205),chassis)
cube('Plaque montage gratte',(0,.30,.182),(.36,.26,.021),darkmetal,mount,.004)
for s in [-1,1]:
    cube('Oreille axe',(s*.14,.30,.213),(.019,.12,.09),darkmetal,mount,.003)
    bolt('Goupille bras',(s*.151,.3,.205),(s,0,0),.015,mount)
lift=empty('TRX_PLOW_LIFT',(0,.30,.205),mount)
for s in [-1,1]:
    tube('Tube poussée triangle',[(s*.143,.30,.205),(s*.17,.629,.21),(s*.16,.95,.22),(s*.095,1.283,.212)],.025,darkmetal,lift,4,20)
    tube('Renfort diagonale',[(s*.153,.629,.21),(-s*.095,1.23,.212)],.018,darkmetal,lift,5,16)
cube('Traverse bras',(0,.87,.214),(.35,.070,.047),darkmetal,lift,.006)
yaw=empty('TRX_PLOW_YAW',(0,1.282,.212),lift)
# sector and adjustment holes visibly modelled as recessed black inserts
cylinder('Secteur orientation',(0,1.282,.193),(0,1.282,.224),.142,darkmetal,lift,96)
for k in [-2,-1,0,1,2]:
    a=math.radians(k*15);cylinder('Trou indexage',(.109*sin(a),1.282+.109*cos(a),.223),(.109*sin(a),1.282+.109*cos(a),.225),.008,black,lift,20)
cylinder('Goupille angle',(0,1.393,.223),(0,1.393,.262),.007,chrome,yaw,24)
tube('Manette goupille',[(0,1.393,.260),(.028,1.393,.270),(.049,1.393,.270)],.006,steel,yaw,4,12)
trip=empty('TRX_PLOW_TRIP',(0,1.43,.167),yaw)
# Blade opens toward +Y, curved cross section lower cutting edge forward.
# 48 in = 1.2192m at outer edges, height .438m. Smooth curved cylindrical moldboard.
width=1.2192; H=.438
def blade_y(t):return 1.55-.133*sin(pi*t)+.025*t
def blade_z(t):return .026+H*t
vs=[];fs=[];nx=40;nz=36
for j in range(nz+1):
    t=j/nz
    for i in range(nx+1):
        x=(i/nx-.5)*width;y=blade_y(t)+.014*(abs(x)/(width/2))**6
        vs.append((x,y,blade_z(t)))
for j in range(nz):
    for i in range(nx):
        a=j*(nx+1)+i;fs.append((a,a+1,a+nx+2,a+nx+1))
board=mesh('Lame acier cintrée 48in',vs,fs,bladepaint,trip)
mod=board.modifiers.new('Acier 5mm','SOLIDIFY');mod.thickness=.005;bevel(board,.0015,2)
# Wear edge and bolt heads along entire blade. Exact width intentionally no protrusion.
cube('Couteau acier remplaçable',(0,1.562,.036),(width,.013,.072),bladeedge,trip,.004,rot=(-.17,0,0))
for i in range(13):
    x=-.56+i*.0933;bolt('Boulon lame',(x,1.571,.061),(0,1,0),.008,trip)
tube('Lèvre supérieure',[(-width/2+.006,blade_y(1),blade_z(1)),(width/2-.006,blade_y(1),blade_z(1))],.006,bladepaint,trip,1,16)
for x in [-.54,-.31,-.12,.12,.31,.54]:
    tube('Nervure de rigidité',[(x,blade_y(.065)-.028,blade_z(.065)),(x,blade_y(.3)-.028,blade_z(.3)),(x,blade_y(.65)-.028,blade_z(.65)),(x,blade_y(.98)-.028,blade_z(.98))],.013,bladepaint,trip,6,12)
for s in [-1,1]:
    cube('Oreille basculement',(s*.18,1.35,.17),(.025,.125,.14),darkmetal,trip,.004)
    cylinder('Axe trip',(s*.194,1.43,.167),(s*.211,1.43,.167),.016,steel,yaw,32)
    # trip-return springs on rear face
    a=Vector((s*.23,1.30,.23));b=Vector((s*.23,1.48,.42));d=(b-a);u=Vector((1,0,0));v=d.normalized().cross(u);pts=[]
    for j in range(181):
        t=j/180;pts.append(a+d*t+.023*(u*cos(16*pi*t)+v*sin(16*pi*t)))
    tube('Ressort sécurité bascule',pts,.004,chrome,yaw,1,12)
    tube('Support patin',[(s*.46,1.40,.18),(s*.46,1.40,.09),(s*.46,1.40,.045)],.011,steel,trip,4,16)
    # horizontal round skid shoe
    cylinder('Patin réglable',(s*.46,1.40,.002),(s*.46,1.40,.024),.048,bladeedge,trip,48)
    for j in range(4):cylinder('Rondelle réglage',(s*.46,1.40,.045+j*.009),(s*.46,1.40,.05+j*.009),.020,steel,trip,24)
hookpoint=empty('TRX_PLOW_LIFT_EYE',(0,1.14,.229),lift)
tube('Anneau arrimage',[(-.023,1.14,.215),(-.022,1.14,.236),(0,1.14,.248),(.022,1.14,.236),(.023,1.14,.215)],.006,chrome,lift,5,16)
hook=empty('TRX_WINCH_HOOK',(0,1.14,.267),hookpoint)
tube('Crochet câble',[(0,1.14,.267),(0,1.14,.247),(.017,1.14,.235),(.028,1.14,.247),(.015,1.14,.257)],.006,steel,hook,7,16)
# Cable unit along local +Z with exact bind and baked visual demo. Runtime can re-pose.
def cable_mesh():
    N=16;v=[(.0025*cos(2*pi*i/N),.0025*sin(2*pi*i/N),z) for z in [0,1] for i in range(N)]
    f=[(i,(i+1)%N,(i+1)%N+N,i+N) for i in range(N)]
    o=mesh('TRX_WINCH_CABLE',v,f,wire,root);o.rotation_mode='QUATERNION';return o
cable=cable_mesh()
def update_cable():
    bpy.context.view_layer.update()
    a=fair.matrix_world.translation;b=hook.matrix_world.translation;d=b-a
    cable.location=a;cable.rotation_quaternion=d.to_track_quat('Z','Y');cable.scale=(1,1,d.length)
def keys(o,path,frame):o.keyframe_insert(data_path=path,frame=frame)
def pose(f,angle,yawdeg=0,tripdeg=0,toggle=0):
    scene.frame_set(f);lift.rotation_euler.x=math.radians(angle);yaw.rotation_euler.z=math.radians(yawdeg);trip.rotation_euler.x=math.radians(tripdeg)
    sw.rotation_euler.x=math.radians(toggle)
    update_cable();spool.rotation_euler.x=(math.hypot(.439-.267,.99-1.14)-cable.scale.z)/.042
    for o in [lift,yaw,trip,sw,spool]:keys(o,'rotation_euler',f)
    update_cable();keys(cable,'location',f);keys(cable,'rotation_quaternion',f);keys(cable,'scale',f)
# dense sampled lift so cable never flies off attachment; named phase timeline, independent named pivots.
for frame in range(1,151):
    if frame<=36:a=13*(frame-1)/35;y=t=0;toggle=-12 if frame>1 else 0
    elif frame<=50:a=13;y=t=toggle=0
    elif frame<=85:a=13*(85-frame)/35;y=t=0;toggle=12
    elif frame<=110:a=0;y=25*sin(pi*(frame-85)/25);t=toggle=0
    elif frame<=130:y=0;phase=sin(pi*(frame-110)/20);a=2.2*phase;t=-21*phase;toggle=0
    else:a=y=t=toggle=0
    pose(frame,a,y,t,toggle)
scene.frame_start=1;scene.frame_end=150
for f,n in [(1,'Gratte basse'),(36,'Gratte haute'),(50,'Descente'),(85,'Float'),(97,'Angle'),(120,'Bascule'),(150,'Repos')]:scene.timeline_markers.new(n,frame=f)
scene.frame_set(1)
# Correct stock outer envelope while retaining axle spacing and nominal tire geometry.
steerbar.location.z += .0135
for ob in list(ASSET.objects):
    if ob.name.startswith(('Garde avant','Traverse pare-choc')):ob.location.y-=.0105
    if ob.name.startswith(('Pare-choc arrière','Feu arrière boîtier','TRX_TAIL_LENS','Strie feu arrière','Plat attelage','Boule attelage','TRX_TOW_REAR')):ob.location.y+=.010
bpy.context.view_layer.update()
# Fix mesh orientations, not every polygon smooth on hardware. Ensure children with correct transform.
# Design metadata embedded
root['plow_width_m']=width;root['wheelbase_m']=1.238;root['stock_width_m']=1.110;root['stock_length_m']=1.910;root['stock_height_m']=1.085
root['reference_status']='reconstruction dimensions nominales; tread patterns and accessory not scan-certified'
# stage file before adding studio objects. Export selected asset ONLY.
bpy.ops.object.select_all(action='DESELECT')
for o in ASSET.objects:o.select_set(True)
bpy.context.view_layer.objects.active=root
bpy.ops.export_scene.gltf(filepath=str(OUT/'trx300fw-1994.glb'),export_format='GLB',use_selection=True,export_apply=True,export_animations=True,export_animation_mode='SCENE',export_extras=True,export_yup=True,export_normals=True,export_materials='EXPORT')
# Blender can emit one clip per animated object: merge tracks into one synchronized preview.
import struct
glb=OUT/'trx300fw-1994.glb';raw=glb.read_bytes();length=struct.unpack_from('<I',raw,12)[0]
g=json.loads(raw[20:20+length]);anims=g.get('animations',[])
if len(anims)>1:
    samples=[];channels=[]
    for animation in anims:
        off=len(samples);samples.extend(animation['samplers'])
        for channel in animation['channels']:
            channel['sampler']+=off;channels.append(channel)
    g['animations']=[{'name':'TRX_PLOW_DEMO','samplers':samples,'channels':channels}]
    j=json.dumps(g,separators=(',',':'),ensure_ascii=False).encode('utf-8');j+=b' '*(-len(j)%4)
    taildata=raw[20+length:];glb.write_bytes(struct.pack('<4sIII4s',b'glTF',2,20+len(j)+len(taildata),len(j),b'JSON')+j+taildata)
# evaluated counts, bounding box of base vehicle and plow pose
deps=bpy.context.evaluated_depsgraph_get()
tri=0;nv=0
for o in ASSET.objects:
    if o.type=='MESH':
        eo=o.evaluated_get(deps);me=eo.to_mesh();me.calc_loop_triangles();tri+=len(me.loop_triangles);nv+=len(me.vertices);eo.to_mesh_clear()
meta={'mesh_objects':sum(o.type=='MESH' for o in ASSET.objects),'nodes':len(ASSET.objects),'evaluated_vertices':nv,'evaluated_triangles':tri}
# Editable Blender controls. GLB above keeps its sampled animation and runtime nodes.
def prop(name,value,lo,hi,description):
    root[name]=value;root.id_properties_ui(name).update(min=lo,max=hi,soft_min=lo,soft_max=hi,description=description)
def drv(obj,path,index,property,expr='v'):
    fc=obj.driver_add(path,index) if index is not None else obj.driver_add(path)
    dr=fc.driver;dr.type='SCRIPTED';v=dr.variables.new();v.name='v';v.type='SINGLE_PROP';v.targets[0].id=root;v.targets[0].data_path='["'+property+'"]';dr.expression=expr
    return fc
def distance_driver(obj,path,index,expr):
    fc=obj.driver_add(path,index);dr=fc.driver;dr.type='SCRIPTED'
    v=dr.variables.new();v.name='d';v.type='LOC_DIFF';v.targets[0].id=fair;v.targets[1].id=hook
    dr.expression=expr
    return fc
for o in [lift,yaw,trip,sw,spool,cable]:o.animation_data_clear()
prop('PLOW_LIFT_DEG',0.,0.,13.,'0 = bas/float; 13 = relevée')
prop('PLOW_ANGLE_DEG',0.,-25.,25.,'Orientation gauche/droite')
prop('PLOW_TRIP_DEG',0.,-25.,0.,'Bascule sur obstacle')
prop('WINCH_TOGGLE',0.,-1.,1.,'-1 montée, +1 descente, 0 repos')
drv(lift,'rotation_euler',0,'PLOW_LIFT_DEG','v*0.0174532925199433')
drv(yaw,'rotation_euler',2,'PLOW_ANGLE_DEG','v*0.0174532925199433')
drv(trip,'rotation_euler',0,'PLOW_TRIP_DEG','v*0.0174532925199433')
drv(sw,'rotation_euler',0,'WINCH_TOGGLE','v*0.20943951023932')
distance_driver(spool,'rotation_euler',0,'(0.228215-d)/0.042')
cable.location=(0,0,0);cable.rotation_quaternion=(1,0,0,0);cable.scale=(1,1,1)
co=cable.constraints.new('COPY_LOCATION');co.name='Sortie guide-câble';co.target=fair
co=cable.constraints.new('DAMPED_TRACK');co.name='Crochet';co.target=hook;co.track_axis='TRACK_Z'
distance_driver(cable,'scale',2,'d')
prop('STEERING_DEG',0.,-35.,35.,'Guidon et roues avant; triangles et rotules restent des nœuds mécaniques')
steerbar.rotation_mode='AXIS_ANGLE';steerbar.rotation_axis_angle=(0,0,-.336,.942)
drv(steerbar,'rotation_axis_angle',0,'STEERING_DEG','v*0.0174532925199433')
for nm in ['TRX_STEER_FL','TRX_STEER_FR']:
    ob=bpy.data.objects[nm];ob.rotation_mode='AXIS_ANGLE';ob.rotation_axis_angle=(0,0,-sin(math.radians(7)),cos(math.radians(7)))
    drv(ob,'rotation_axis_angle',0,'STEERING_DEG','v*0.0174532925199433')
prop('WHEEL_TRAVEL_M',0.,-2.,2.,'Rotation visible depuis une distance parcourue')
for ob in WHEELS:drv(ob,'rotation_euler',0,'WHEEL_TRAVEL_M','-v/'+str(ob['diameter_m']/2))
for nm in ['TRX_SUSP_FL','TRX_SUSP_FR']:
    ob=bpy.data.objects[nm];val=ob.location.z;pn=nm+'_M'
    prop(pn,0.,-.065,.065,'Compression positive ; course totale 130 mm')
    drv(ob,'location',2,pn,str(val)+'+v')
prop('REAR_SWING_DEG',0.,-9.,9.,'Bras oscillant arrière')
drv(rearax,'rotation_euler',0,'REAR_SWING_DEG','v*0.0174532925199433')
prop('FUEL_CAP_OPEN',0.,0.,1.,'Dévisser et déposer le bouchon')
basez=cap.location.z
drv(cap,'location',2,'FUEL_CAP_OPEN',str(basez)+'+v*0.05')
drv(cap,'rotation_euler',2,'FUEL_CAP_OPEN','v*9.42477796')
prop('SEAT_RELEASE',0.,0.,1.,'Soulèvement selle pour inspection')
drv(seat,'rotation_euler',0,'SEAT_RELEASE','v*-0.75')
for n in ['TRX_BRAKE_L','TRX_BRAKE_R','TRX_THUMB_THROTTLE','TRX_SHIFT','TRX_REAR_BRAKE_PEDAL','TRX_IGNITION']:
    prop(n,0.,0.,1.,n+' course normalisée')
    drv(bpy.data.objects[n],'rotation_euler',2 if 'BRAKE_L' in n or 'BRAKE_R' in n or 'THROTTLE' in n or 'IGNITION' in n else 0,n,'v*0.35')
for ob in WHEELS:
    capnode=bpy.data.objects[ob.name+'_CAP'];pn=ob.name+'_CAP_OPEN';val=capnode.location.x
    prop(pn,0.,0.,1.,'Déposer cabochon')
    drv(capnode,'location',0,pn,str(val)+'+v*'+str(-.045 if ob.name.endswith('L') else .045))
for pn,ma in [('NEUTRAL',neutral),('REVERSE',reverse),('OIL_HIGH_TEMP',oil),('HEADLIGHT',head),('TAIL_LIGHT',tail)]:
    prop(pn,0.,0.,1.,'Intensité lumineuse normalisée')
    sock=ma.node_tree.nodes.get('Principled BSDF').inputs['Emission Strength']
    drv(sock,'default_value',None,pn,'v*3')
# With the demo action assigned, scrub frames 1-150. Unlink this action for manual sliders.
for frame in range(1,151):
    if frame<=36:a=13*(frame-1)/35;y=t=0;toggle=-1 if frame>1 else 0
    elif frame<=50:a=13;y=t=toggle=0
    elif frame<=85:a=13*(85-frame)/35;y=t=0;toggle=1
    elif frame<=110:a=0;y=25*sin(pi*(frame-85)/25);t=toggle=0
    elif frame<=130:y=0;phase=sin(pi*(frame-110)/20);a=2.2*phase;t=-21*phase;toggle=0
    else:a=y=t=toggle=0
    for p,val in [('PLOW_LIFT_DEG',a),('PLOW_ANGLE_DEG',y),('PLOW_TRIP_DEG',t),('WINCH_TOGGLE',toggle)]:
        root[p]=float(val);root.keyframe_insert(data_path='["'+p+'"]',frame=frame)
if root.animation_data and root.animation_data.action:root.animation_data.action.name='TRX_PLOW_DEMO'
scene.frame_set(1)

# Studio preview, no studio components exported.
active=STUDIO;floor=mat('Fond studio',(.107,.118,.132),rough=.72)
cube('Studio sol',(0,0,-.045),(200,200,.08),floor,None,0)
world=bpy.data.worlds.new('Studio World');scene.world=world;world.use_nodes=True;world.node_tree.nodes['Background'].inputs[0].default_value=(.16,.19,.24,1);world.node_tree.nodes['Background'].inputs[1].default_value=.55
def area(n,p,power,size,color,target=(0,.1,.45)):
    d=bpy.data.lights.new(n,'AREA');d.energy=power;d.shape='DISK';d.size=size;d.color=color;o=bpy.data.objects.new(n,d);active.objects.link(o);o.location=p;o.rotation_euler=(Vector(target)-o.location).to_track_quat('-Z','Y').to_euler()
area('Softbox principale',(3.1,3.1,4.8),380,3.2,(1,.89,.78))
area('Fill gauche',(-3,-.8,2.7),270,2.8,(.74,.83,1))
area('Rim arrière',(0,-3.2,4.2),560,2.4,(1,.96,.88))
d=bpy.data.cameras.new('Camera');cam=bpy.data.objects.new('Camera',d);active.objects.link(cam);scene.camera=cam;d.type='ORTHO'
def cam_at(p,target,scale):
    cam.location=p;cam.rotation_euler=(Vector(target)-cam.location).to_track_quat('-Z','Y').to_euler();d.ortho_scale=scale
cam_at((3.1,4.3,2.38),(0,.30,.50),2.92)
scene.render.engine='CYCLES';scene.cycles.samples=48;scene.cycles.use_denoising=False
scene.render.resolution_x=1400;scene.render.resolution_y=1050;scene.render.resolution_percentage=100
scene.view_settings.view_transform='AgX'
scene.render.image_settings.file_format='JPEG';scene.render.image_settings.quality=91
# select root and attractive viewport in editable Blend
bpy.ops.object.select_all(action='DESELECT');root.select_set(True);bpy.context.view_layer.objects.active=root
for screen in bpy.data.screens:
    for a in screen.areas:
        if a.type=='VIEW_3D':
            a.spaces.active.region_3d.view_distance=3.5;a.spaces.active.region_3d.view_location=(0,.3,.48);a.spaces.active.region_3d.view_rotation=cam.rotation_euler.to_quaternion();a.spaces.active.shading.type='MATERIAL'
scene.render.filepath=str(OUT/'Apercu.jpg')
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'trx300fw-1994.blend'),compress=True)
(OUT/'mesh-stats.json').write_text(json.dumps(meta,indent=2))
if not args.no_render:
    bpy.ops.render.render(write_still=True)
    cam_at((-3.9,-3.5,1.9),(0,.30,.48),3.15);scene.render.filepath=str(OUT/'Arriere.jpg');bpy.ops.render.render(write_still=True)
    cam_at((.5,-1.05,1.95),(0,.28,.92),1.03);scene.render.filepath=str(OUT/'Cockpit.jpg');bpy.ops.render.render(write_still=True)
    scene.frame_set(36);cam_at((3.8,1.7,1.6),(0,.3,.53),2.92);scene.render.filepath=str(OUT/'Gratte-haute.jpg');bpy.ops.render.render(write_still=True)
print('OASIS_TRX_DONE',meta)
