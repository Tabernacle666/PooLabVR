"""OASIS Rockstar 1994. Build the editable master and the game mesh in metres."""
import json
import math
from pathlib import Path
import sys

import bpy
from mathutils import Vector, Quaternion, Matrix
from math import pi, cos, sin

OUT=Path(sys.argv[sys.argv.index('--')+1]).resolve()
HD='--master' in sys.argv
OUT.mkdir(parents=True,exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene
scene.unit_settings.system='METRIC'
scene.unit_settings.length_unit='METERS'

def collection(name):
    col=bpy.data.collections.new(name)
    scene.collection.children.link(col)
    return col

KIT=collection('Rockstar · 1994')
STANDS=collection('Pieds, pédales et connexions')
STICKS=collection('Baguettes et maillets')
SEAT=collection('Banc')
REF=collection('Atelier de présentation')

def rgb(hex_color):
    values=[int(hex_color[i:i+2],16)/255 for i in (0,2,4)]
    return tuple(v/12.92 if v<.04045 else ((v+.055)/1.055)**2.4 for v in values)

def make_mat(name,color,metal,rough,coat=0):
    mat=bpy.data.materials.new(name)
    mat.diffuse_color=(*rgb(color),1)
    mat.use_nodes=True
    bs=mat.node_tree.nodes.get('Principled BSDF')
    bs.inputs['Base Color'].default_value=mat.diffuse_color
    bs.inputs['Roughness'].default_value=rough
    bs.inputs['Metallic'].default_value=metal
    if coat:
        bs.inputs['Coat Weight'].default_value=coat
        bs.inputs['Coat Roughness'].default_value=.24
    return mat

red=make_mat('Rhodoïd rouge vin · laque profonde','68162C',.28,.31,.38)
rededge=make_mat('Filet rouge sombre','410F1C',.14,.37)
steel=make_mat('Chrome poli','C7CED0',.91,.22)
brushed=make_mat('Acier usiné · satiné','A5A6A9',.85,.37)
darkmetal=make_mat('Acier bruni et chaîne','393B3B',.73,.42)
black=make_mat('Caoutchouc noir','262426',0,.74)
blackhead=make_mat('Membrane résonante noire','332F34',.18,.40)
headmat=make_mat('Peau de frappe sablée','EBE4D1',0,.64)
underhead=make_mat('Film résonant gris ivoire','B7B1A1',.08,.43)
felt=make_mat('Feutre de serrage','353133',0,.86)
felt_white=make_mat('Feutre compact','B9AA8B',0,.87)
wood=make_mat('Hickory huilé','BC8D57',0,.39)
plylight=make_mat('Contreplaqué · pli clair','AE8760',0,.49)
plydark=make_mat('Contreplaqué · pli foncé','795B43',0,.53)
bronze=make_mat('Bronze B20 · surface tournée','C1964F',.81,.30)
bronzedark=make_mat('Bronze B20 · lignes de tour','86642E',.81,.43)
bronzeedge=make_mat('Bronze B20 · tranche polie','CFA767',.89,.23)
seatmat=make_mat('Vinyle noir grainé','302B2D',0,.53,.12)
threadmat=make_mat('Fil de couture anthracite','554B48',0,.71)
scuff=make_mat('Traces de baguettes sur la peau','A49C8B',0,.77)
scraped=make_mat('Traces de main dans le bronze','8F6737',.65,.46)

def fine_bump(mat,scale,strength,distance):
    if not HD: return
    n=mat.node_tree.nodes
    links=mat.node_tree.links
    tex=n.new('ShaderNodeTexNoise')
    tex.inputs['Scale'].default_value=scale
    tex.inputs['Detail'].default_value=2
    bump=n.new('ShaderNodeBump')
    bump.inputs['Strength'].default_value=strength
    bump.inputs['Distance'].default_value=distance
    links.new(tex.outputs['Fac'],bump.inputs['Height'])
    links.new(bump.outputs['Normal'],n.get('Principled BSDF').inputs['Normal'])

for mat,scale,strength,distance in [(headmat,245,.29,.00007),(bronze,410,.24,.000075),
    (red,490,.11,.00009),(felt,182,.65,.0002),(felt_white,215,.55,.0002),
    (seatmat,260,.38,.00019),(wood,135,.13,.00016),(brushed,410,.16,.00005)]:
    fine_bump(mat,scale,strength,distance)

def place(obj,pos=(0,0,0),parent=None,col=KIT,q=None):
    col.objects.link(obj)
    obj.parent=parent
    obj.location=pos
    if q is not None:
        obj.rotation_mode='QUATERNION'
        obj.rotation_quaternion=q
    return obj

def root(name,pos=(0,0,0),parent=None,col=KIT,q=None):
    obj=place(bpy.data.objects.new(name,None),pos,parent,col,q)
    obj.empty_display_size=.02
    return obj

def mesh(name,v,f,mat=None,parent=None,pos=(0,0,0),col=KIT,q=None,smooth=True):
    m=bpy.data.meshes.new(name)
    m.from_pydata(v,[],f)
    m.update()
    obj=place(bpy.data.objects.new(name,m),pos,parent,col,q)
    if mat: m.materials.append(mat)
    if smooth:
        for poly in m.polygons: poly.use_smooth=True
    return obj

def lathe(name,profile,mat,parent,pos=(0,0,0),radial=None,col=KIT,q=None,mod=None):
    n=radial or (224 if HD else 80)
    table=[(sin(pi*2*i/n),cos(pi*2*i/n)) for i in range(n)]
    v=[]
    f=[]
    for j,(r,z) in enumerate(profile):
        for i,(s,c) in enumerate(table):
            rr,zz=(r,z) if mod is None else mod(r,z,j,2*pi*i/n)
            v.append((rr*c,rr*s,zz))
    for j in range(len(profile)-1):
        for i in range(n):
            k=j*n+i
            nxt=j*n+(i+1)%n
            f.append((k,k+n,nxt+n,nxt))
    return mesh(name,v,f,mat,parent,pos,col,q)

def ring(name,r,z,w,t,mat,parent,col=KIT):
    b=min(w,t)*.24
    return lathe(name,[(r-w,z+b),(r-w,z+t-b),(r-w+b,z+t),(r-b,z+t),(r,z+t-b),
                     (r,z+b),(r-b,z),(r-w+b,z),(r-w,z+b)],mat,parent,col=col)

def cylinder(name,r,depth,mat,parent,pos=(0,0,0),q=None,n=None,col=KIT):
    b=min(r*.18,depth*.18)
    return lathe(name,[(.000001,depth*.5),(r-b,depth*.5),(r,depth*.5-b),
                       (r,-depth*.5+b),(r-b,-depth*.5),(.000001,-depth*.5)],
                 mat,parent,pos,n or (72 if HD else 28),col,q)

def link_mesh(ref,name,parent,pos=(0,0,0),q=None,col=KIT):
    return place(bpy.data.objects.new(name,ref.data),pos,parent,col,q)

def cuboid(name,size,mat,parent,pos=(0,0,0),bevel=.002,col=KIT,q=None):
    x,y,z=(s/2 for s in size)
    v=[(a*x,b*y,c*z) for c in (-1,1) for b in (-1,1) for a in (-1,1)]
    f=[(0,2,3,1),(4,5,7,6),(0,1,5,4),(3,2,6,7),(2,0,4,6),(1,3,7,5)]
    obj=mesh(name,v,f,mat,parent,pos,col,q,False)
    if bevel:
        m=obj.modifiers.new('Rayon de fonderie','BEVEL')
        m.width=bevel
        m.segments=5 if HD else 2
        norm=obj.modifiers.new('Normales pondérées','WEIGHTED_NORMAL')
        norm.keep_sharp=True
    return obj

def rod(name,a,b,r,mat,parent,col=KIT,n=None):
    a,b=Vector(a),Vector(b)
    delta=b-a
    return cylinder(name,r,delta.length,mat,parent,(a+b)*.5,delta.to_track_quat('Z','Y'),n,col)

def tube_mesh(name,centers,radius,mat,parent,col=KIT,detail=None):
    n=detail or (12 if HD else 6)
    vertices=[]
    faces=[]
    for i,C in enumerate(centers):
        tangent=Vector(centers[min(i+1,len(centers)-1)])-Vector(centers[max(i-1,0)])
        tangent.normalize()
        seed=Vector((0,0,1)) if abs(tangent.z)<.8 else Vector((1,0,0))
        u=tangent.cross(seed).normalized()
        v=tangent.cross(u).normalized()
        vertices.extend(Vector(C)+radius*(u*cos(2*pi*j/n)+v*sin(2*pi*j/n)) for j in range(n))
    for i in range(len(centers)-1):
        for j in range(n):
            faces.append((i*n+j,i*n+(j+1)%n,(i+1)*n+(j+1)%n,(i+1)*n+j))
    return mesh(name,vertices,faces,mat,parent,col=col)

def coil(name,parent,r,wire,turns,height,mat,col=KIT,n=None):
    n=n or max(24,round(turns*(22 if HD else 8)))
    path=[(r*cos(2*pi*turns*i/n),r*sin(2*pi*turns*i/n),height*i/n) for i in range(n+1)]
    return tube_mesh(name,path,wire,mat,parent,col)

def torus(name,parent,major,minor,pos=(0,0,0),q=None,mat=steel,col=KIT):
    n,m=(96,16) if HD else (36,8)
    v=[((major+minor*cos(2*pi*j/m))*cos(2*pi*i/n),
        (major+minor*cos(2*pi*j/m))*sin(2*pi*i/n),minor*sin(2*pi*j/m)) for i in range(n) for j in range(m)]
    f=[(i*m+j,((i+1)%n)*m+j,((i+1)%n)*m+(j+1)%m,i*m+(j+1)%m) for i in range(n) for j in range(m)]
    return mesh(name,v,f,mat,parent,pos,col,q)

def membrane(name,parent,r,z,mat,sign):
    bands=46 if HD else 12
    n=360 if HD else 128
    profile=[]
    for j in range(bands+1):
        s=j/bands
        profile.append((max(r*s,.000001),z+sign*(-.00025*(1-s*s)**2)))
    profile.extend([(r-.001,z-sign*.00025),(.000001,z-sign*.00035)])
    if sign<0: profile.reverse()
    obj=lathe(name,profile,mat,parent,radial=n)
    obj['role']='membrane'
    obj['diametre_m']=r*2
    return obj

# Shared machine parts retain separate origins in every drum.
PARTS={}
def fitting(name,r,d,assembly,index,count,shell=False):
    phi=(index+(0.0 if shell else .5))*2*pi/count
    C=root(name,(r*cos(phi),r*sin(phi),0),assembly,
           q=Quaternion((0,0,1),phi))
    # Pad and casting follow the outside shell. The tapped receiver ends in each direction.
    for side in (-1,1):
        end=side*(d*.5-.058)
        C2=root(('Tirant haut' if side>0 else 'Tirant bas'),(0,0,end),C,
                q=Quaternion((1,0,0),0 if side>0 else pi))
        for key,build,position in [
            ('gasket',lambda:cuboid('Jonc isolant',(.004,.023,.038),black,C2,bevel=.001),(0,0,0)),
            ('casting',lambda:cuboid('Coquille chromée',(.021,.021,.035),steel,C2,bevel=.0060),(.011,0,0)),
            ('socket',lambda:cylinder('Insert taraudé',.0077,.013,brushed,C2),(.014,0,.019)),
            ('shaft',lambda:cylinder('Tige de tension',.00235,.038,steel,C2),(.014,0,.038)),
            ('hex',lambda:cylinder('Tête carrée de tension',.0043,.007,steel,C2,n=4),(.014,0,.061)),
            ('washer',lambda:torus('Rondelle du tirant',C2,.0041,.00112,mat=brushed),(.014,0,.056)),
            ('thread',lambda:coil('Filet du tirant',C2,.00245,.00032,17,.0145,steel),(.014,0,.023))]:
            if key not in PARTS:
                obj=build()
                obj.location=position
                PARTS[key]=obj
            else:
                link_mesh(PARTS[key],PARTS[key].name,C2,position)
        if shell:
            cuboid('Griffe de cercle',(.021,.027,.009),steel,C2,(.003,0,.050),.003)

def drum(name,diam,depth,count,pos,q=None,is_kick=False,is_snare=False):
    r=diam*.0127
    d=depth*.0254
    D=root(name,pos,q=q)
    for k,v in {'diametre_m':r*2,'profondeur_m':d,'type':'caisse claire' if is_snare else 'grosse caisse' if is_kick else 'tom','tirants_par_face':count}.items():D[k]=v
    wall=.00125 if is_snare else .009
    hw=d*.5
    red_or_chrome=brushed if is_snare else red
    p=[(r-wall,-hw+.006),(r-wall,-hw+.009),(r-wall,hw-.010),(r-.002,hw-.004),
       (r,hw-.005),(r,-hw+.005),(r-.002,-hw+.004),(r-wall,-hw+.006)]
    lathe('Fût acier embouti' if is_snare else 'Fût rouge vin',p,red_or_chrome,D)
    if not is_snare:
        for side in (-1,1):
            for i in range(7):
                radius=r-.001-i*.00108
                ring('Pli de bois à la portée',radius,side*(hw-.005)-.001,.00075,.0015,plydark if i%2 else plylight,D)
            ring('Retour du revêtement',r+.0007,side*(hw-.014),.0011,.002,rededge,D)
    for side in (-1,1):
        Z=side*hw
        membrane('Peau de frappe' if side>0 else 'Peau de résonance',D,r-.001,Z,
                 headmat if side>0 else blackhead if is_kick else underhead,side)
        ring('Collet de la peau',r+.0045,Z-.004,.007,.008,brushed,D)
        ring('Cercle bois' if is_kick else 'Cercle acier à triple rebord',
             r+(.012 if is_kick else .015),Z-(.008 if side>0 else .018),.010 if is_kick else .006,
             .026 if is_kick else .019,wood if is_kick else steel,D)
        if is_kick:
            ring('Incrustation rouge du cercle',r+.0121,Z-.004,.0012,.008,red,D)
    for i in range(count):
        fitting('Coquilles et vis %02d'%i,r+.001,d,D,i,count,is_kick)
    vent=root('Évent du fût',(r,0,.017),D,q=Quaternion((0,1,0),pi/2))
    ring('Œillet d’évent',.0075,-.001,.003,.004,brushed,vent)
    cylinder('Intérieur de l’évent',.0043,.001,black,vent,(0,0,-.003),n=24)
    # Irregular hairline marks left by previous sessions. They stay attached to the head.
    for i in range(36 if HD else 14):
        a=(i*2.399963)% (2*pi)
        rr=r*(.09+.64*((i*17)%41)/41)
        L=.004+(i%7)*.002
        dx,dy=cos(a*.7),sin(a*.7)
        x,y=rr*cos(a),rr*sin(a)
        z=hw-.00025*(1-(rr/(r-.001))**2)**2+.000034
        mesh('Marque de frappe',[(x-dx*L*.5,y-dy*L*.5,z),
            (x+dx*L*.5,y+dy*L*.5,z),(x+dx*L*.3-dy*.00023,y+dy*L*.3+dx*.00023,z)],[(0,1,2)],scuff,D,smooth=False)
    return D

master=root('KIT · centre du sol entre les pédales')
kick=drum('RTB · grosse caisse 22 × 16',22,16,8,(0,.59,.309),Quaternion((1,0,0),pi/2),True)
left=drum('RTT · tom aigu 12 × 10',12,10,6,(-.175,.54,.81),Quaternion((1,0,0),.24))
right=drum('RTT · tom médium 13 × 11',13,11,6,(.168,.555,.815),Quaternion((1,0,0),.24))
floor=drum('RTF · tom basse 16 × 16',16,16,8,(.458,.27,.53))
snare=drum('RS106 · caisse claire acier 14 × 6½',14,6.5,8,(-.199,.153,.62),Quaternion((1,0,0),.08),is_snare=True)
for item in (kick,left,right,floor,snare):item.parent=master

# Snare wires, ends, and independent strainer lever.
wiregroup=root('Timbre · fils et attaches',(0,0,-.086),snare)
for i in range(20):
    y=-.022+i*.00232
    count=1152 if HD else 352
    path=[(-.133+.266*j/count,y+.00054*sin(j*2*pi*114/count),-.00054*cos(j*2*pi*114/count)) for j in range(count+1)]
    tube_mesh('Fil de timbre %02d'%i,path,.00023,steel,wiregroup)
for x in (-.138,.138):
    cuboid('Plaquette de timbre',(.022,.056,.0026),brushed,wiregroup,(x,0,-.001),.0006)
strainer=root('Déclencheur du timbre',(0,-.196,0),snare)
cuboid('Corps du déclencheur',(.054,.018,.052),steel,strainer,bevel=.004)
lever=root('Levier de timbre · axe',(0,-.013,.019),strainer)
rod('Bras chromé',(-.023,0,0),(-.054,0,.045),.0045,steel,lever)
cuboid('Poignée du timbre',(.021,.015,.010),black,lever,(-.056,0,.046),.003)

def stand(name,base,height,tilt=0.,boom=None,movable=False):
    D=root(name,base,master,STANDS)
    rod('Tube inférieur',(0,0,.06),(0,0,height*.57),.017,steel,D,STANDS)
    rod('Tube supérieur',(0,0,height*.48),(0,0,height-.030),.0112,steel,D,STANDS)
    for z in (.09,.236,height*.57,height-.087):
        cylinder('Collier chromé',.025,.033,brushed,D,(0,0,z),col=STANDS)
        rod('Vis de blocage',(.014,0,z),(.038,0,z),.005,steel,D,STANDS)
        cuboid('Papillon de réglage',(.012,.038,.009),steel,D,(.037,0,z),.003,STANDS)
    for i in range(3):
        a=(i+.19)*2*pi/3
        x,y=cos(a),sin(a)
        foot=(x*.251,y*.251,.017)
        rod('Jambe double embase',(0,0,.225),foot,.009,steel,D,STANDS)
        for shift in (-1,1):
            rod('Renfort de pied',(0,0,.103),(x*.161-y*.008*shift,y*.161+x*.008*shift,.096),.004,brushed,D,STANDS)
        cylinder('Patin antidérapant',.019,.037,black,D,foot,Quaternion((0,1,0),pi/2),24,STANDS)
    head=(0,0,height)
    if boom:
        head=boom
        rod('Perche de cymbale',(-boom[0]*.32,-boom[1]*.32,height-.165),head,.0085,steel,D,STANDS)
        cylinder('Contrepoids de perche',.019,.062,darkmetal,D,(-boom[0]*.38,-boom[1]*.38,height-.173),col=STANDS)
    mount=root('Rotule porte-cymbale',head,D,STANDS,Quaternion((1,0,0),tilt))
    cylinder('Axe et vis de cymbale',.0057,.067,steel,mount,(0,0,.018),col=STANDS)
    cylinder('Feutre inférieur',.023,.014,felt,mount,(0,0,-.007),col=STANDS)
    if not movable:
        cylinder('Feutre supérieur',.019,.009,felt,mount,(0,0,.016),col=STANDS)
        cuboid('Écrou papillon',(.032,.009,.009),steel,mount,(0,0,.029),.003,STANDS)
    return D,mount

def cymbal(name,mount,diam,bell,arch,t):
    C=root(name,(0,0,0),mount)
    R=diam*.0127
    C['diametre_m']=R*2
    C['role']='plaque de bronze, flexion'
    # The dome, bow and turning lines use a continuous lathed profile.
    n=864 if HD else 224
    bands=374 if HD else 61
    rings=[]
    for j in range(bands+1):
        u=j/bands
        radius=.0062+(R-.0062)*u
        z=arch*(1-u*u)+bell*max(0,1-(u/.268)**1.8)**2
        ridge=(.000045 if HD else .000026)*sin(2*pi*u*78)
        rings.append((radius,z+ridge))
    def wobble(r,z,j,a):
        u=r/R
        # Shallow hammer marks and gentle circumferential variation.
        delta=(.000105*sin(a*19+u*83)*sin(a*37-u*109)+.000048*cos(a*61+u*130))*u*u
        return r,z+delta
    p=rings+[(a,b-t*(.83+.42*(1-a/R))) for a,b in rings[::-1]]+[rings[0]]
    O=lathe('Disque tourné, cloche et tranche',p,bronze,C,radial=n,mod=wobble)
    O.data.materials.append(bronzedark);O.data.materials.append(bronzeedge)
    for j,face in enumerate(O.data.polygons):
        row=j//n
        if row in (bands,2*bands+1):face.material_index=2
        elif row%11==4 or row%23==8:face.material_index=1
    for i in range(51 if HD else 17):
        a=i*2.39996
        u=.44+.54*((i*13)%53)/53
        rr=.0062+(R-.0062)*u
        angle=.018+(i%6)*.006
        z=arch*(1-u*u)+.00005
        verts=[(rr*cos(a),rr*sin(a),z),
               ((rr+.0021)*cos(a+angle),(rr+.0021)*sin(a+angle),z-.0002),
               (rr*cos(a+angle*.8),rr*sin(a+angle*.8),z+.000035)]
        mesh('Marque dans le bronze',verts,[(0,1,2)],scraped,C,smooth=False)
    return C

HH,M=stand('HH45 · pied de charleston',(-.481,.157,0),.895,.06,movable=True)
cymbal('Charleston inférieur · 14 po',M,14,.019,.016,.00165)
shaft=root('Charleston · tige mobile',(0,0,.019),M,STANDS)
cymbal('Charleston supérieur · 14 po',shaft,14,.020,.015,.00130)
cylinder('Embrayage démontable',.011,.025,steel,shaft,(0,0,.052),col=STANDS)
CC,CM=stand('HC62 · pied de crash',(-.529,.64,0),1.157,.24,boom=(.042,-.054,1.174))
cymbal('Crash Medium Thin · 16 po',CM,16,.022,.017,.00108)
RR,RM=stand('Pied de ride',(.67,.66,0),1.005,-.26,boom=(-.114,-.05,1.019))
cymbal('Ride Medium · 20 po',RM,20,.029,.020,.00175)

# Snare basket.
basket=root('HS50 · panier de caisse claire',(-.199,.153,0),master,STANDS)
rod('Tube inférieur',(0,0,.083),(0,0,.392),.017,steel,basket,STANDS)
rod('Tube réglable',(0,0,.27),(0,0,.532),.012,brushed,basket,STANDS)
for i in range(3):
    a=(i+.08)*2*pi/3
    x,y=cos(a),sin(a)
    rod('Jambe de caisse claire',(0,0,.19),(.215*x,.215*y,.02),.009,steel,basket,STANDS)
    cylinder('Pied souple',.016,.028,black,basket,(.215*x,.215*y,.015),col=STANDS)
    rod('Bras du panier',(0,0,.480),(.172*x,.172*y,.525),.0068,steel,basket,STANDS)
    cuboid('Mâchoire du panier',(.031,.027,.016),black,basket,(.172*x,.172*y,.531),.003,STANDS)
# Floor tom legs include shell brackets and independent elastomer end-caps.
for i in range(3):
    a=.32+i*2*pi/3
    x,y=cos(a),sin(a)
    A=(.205*x,.205*y,-.111);B=(.225*x,.225*y,-.420);C=(.268*x,.268*y,-.51)
    rod('Tige de tom basse',A,B,.0058,steel,floor)
    rod('Coude du pied',B,C,.0062,steel,floor)
    cuboid('Support moulé de jambe',(.026,.028,.044),steel,floor,A,.005)
    cylinder('Embout du pied',.016,.025,black,floor,C)
# Tom mount arms and bass spurs.
mount=root('MTH100 · support de toms',(0,.528,.547),master,STANDS)
rod('Tube montant',(0,0,0),(0,0,.21),.017,steel,mount,STANDS)
cylinder('Bloc de rotules',.041,.024,steel,mount,(0,0,.178),col=STANDS)
for s in (-1,1):
    rod('Bras',(.029*s,0,.17),(.144*s,-.018,.207),.012,steel,mount,STANDS)
    cuboid('Serrage du tom',(.042,.027,.027),steel,mount,(.143*s,-.018,.207),.006,STANDS)
    rod('Éperon de grosse caisse',(.223*s,.698,.193),(.319*s,.758,.021),.008,steel,master,STANDS)
    cylinder('Tampon de grosse caisse',.016,.028,black,master,(.319*s,.758,.019),col=STANDS)

def pedal(name,p,is_hi=False):
    D=root(name,p,master,STANDS)
    cuboid('Embase acier',(.11,.251,.013),darkmetal,D,(0,.045,.012),.009,STANDS)
    cuboid('Semelle de talon',(.083,.058,.014),brushed,D,(0,-.055,.033),.006,STANDS)
    rod('Axe de charnière',(-.052,-.039,.034),(.052,-.039,.034),.0048,steel,D,STANDS)
    foot=root('Palette mobile · pivot talon',(0,-.039,.034),D,STANDS,Quaternion((1,0,0),.17))
    cuboid('Palette moulée',(.077,.187,.012),brushed,foot,(0,.089,0),.009,STANDS)
    for i in range(14):
        cuboid('Strie antidérapante',(.058,.0034,.004),darkmetal,foot,(0,.018+i*.0105,.007),.001,STANDS)
    for s in (-1,1):
        cuboid('Montant de palier',(.016,.028,.139),steel,D,(s*.043,.150,.081),.004,STANDS)
    rot=root('Arbre et came de pédale',(0,.150,.144),D,STANDS)
    rod('Arbre traversant',(-.056,0,0),(.056,0,0),.007,steel,rot,STANDS)
    cylinder('Came d’entraînement',.026,.031,brushed,rot,(0,0,0),Quaternion((0,1,0),pi/2),col=STANDS)
    for i in range(12):
        p=(0,.147-(i%3)*.001,.058+i*.0062)
        torus('Maillon de chaîne',D,.0036,.00105,p,
             Quaternion((1,0,0),pi/2) if i%2 else Quaternion((0,1,0),pi/2),darkmetal,STANDS)
    S=root('Ressort de rappel · ancrage',(.054,.142,.024),D,STANDS)
    coil('Ressort de rappel',S,.0054,.00112,18,.101,steel,STANDS)
    if not is_hi:
        beat=root('Batte mobile · pivot arbre',(0,0,0),rot,STANDS)
        rod('Tige de batte',(0,0,0),(0,-.029,.164),.0046,steel,beat,STANDS)
        cylinder('Tête de batte en feutre',.023,.043,felt_white,beat,(0,-.026,.163),Quaternion((1,0,0),pi/2),col=STANDS)
    return D
pedal('HP20 · pédale de grosse caisse',(0,.178,0))
pedal('Pédale de charleston',(-.481,-.018,0),True)

seat=root('HT90 · banc et réglage',(0,-.288,0),master,SEAT)
rod('Tube télescopique',(0,0,.053),(0,0,.48),.019,steel,seat,SEAT)
cylinder('Manchon à vis',.027,.201,brushed,seat,(0,0,.205),col=SEAT)
for i in range(3):
    a=.32+i*2*pi/3;x,y=cos(a),sin(a)
    rod('Jambe chromée',(0,0,.168),(.204*x,.204*y,.023),.0105,steel,seat,SEAT)
    cylinder('Caoutchouc du banc',.018,.031,black,seat,(.204*x,.204*y,.019),col=SEAT)
cylinder('Platine de siège',.129,.013,brushed,seat,(0,0,.466),col=SEAT)
lathe('Assise vinyle rembourrée',[(.000001,.535),(.092,.535),(.136,.532),(.150,.529),
    (.163,.521),(.165,.505),(.164,.485),(.154,.477),(.000001,.477)],seatmat,seat,col=SEAT)
torus('Paspel périphérique',seat,.163,.0021,(0,0,.490),mat=threadmat,col=SEAT)
for i in range(112 if HD else 48):
    a=2*pi*i/(112 if HD else 48)
    b=a+.017
    rod('Point sellier',(.160*cos(a),.160*sin(a),.514),(.160*cos(b),.160*sin(b),.514),.00053,threadmat,seat,SEAT,8)

def stick(name,p,tilt,mallet=False):
    S=root(name,p,master,STICKS,Quaternion((1,0,0),pi/2)@Quaternion((0,1,0),tilt))
    S['longueur_m']=.406 if not mallet else .375
    lathe('Hickory tourné',[(.000001,0),(.0055,0),(.00735,.005),(.00735,.266),
        (.0068,.313),(.0056,.35),(.0031,.382),(.0031,.389),(.0052,.393),(.0048,.403),(.000001,.406)],wood,S,col=STICKS)
    radius=.020 if mallet else None
    if radius:
        lathe('Felt dur pressé',[(max(.000001,radius*sin(t*pi/24)),.403+radius*cos(t*pi/24))
            for t in range(25)],felt_white,S,col=STICKS)
    root('Pointe de contact',(0,0,.422 if mallet else .406),S,STICKS)
stick('Baguette gauche',(-.228,.336,.714),.15)
stick('Baguette droite',(-.173,.336,.718),-.09)
stick('Maillet gauche',(.431,.436,.754),-.18,True)
stick('Maillet droit',(.506,.432,.754),.10,True)

for o in (kick,left,right,floor,snare):
    o['données_vibratoires']='À mesurer sur instrument témoin'
    o['unites_modes']='Hz, s, kg'

def audit():
    dg=bpy.context.evaluated_depsgraph_get()
    counts={}
    for col in (KIT,STANDS,STICKS,SEAT):
        total=0
        for obj in col.objects:
            if obj.type=='MESH':
                m=obj.evaluated_get(dg).data
                total+=sum(len(poly.vertices)-2 for poly in m.polygons)
        counts[col.name]=total
    print('ROCKSTAR_TRIANGLES',sum(counts.values()),json.dumps(counts,ensure_ascii=False),flush=True)

if HD:
    def look(o,p):o.rotation_euler=(Vector(p)-o.location).to_track_quat('-Z','Y').to_euler()
    def area(name,pos,pt,watts,size,color):
        lamp=bpy.data.lights.new(name,'AREA')
        lamp.energy=watts; lamp.size=size; lamp.color=color
        o=place(bpy.data.objects.new(name,lamp),pos,col=REF)
        look(o,pt)
    area('Boîte à lumière principale',(-2.5,-2.2,3.35),(0,.4,.5),470,3.6,(1,.86,.77))
    area('Reflet de studio droit',(2.5,-.2,2.4),(.1,.3,.64),420,2.2,(.69,.80,1))
    area('Contre-jour laiton',(.36,2.6,3.5),(0,.35,.64),560,2.4,(1,.88,.72))
    backdrop=make_mat('Fond ardoise · atelier','403D43',.05,.79)
    cuboid('Sol du studio',(200,200,.02),backdrop,None,(0,0,-.011),0,REF)
    camdata=bpy.data.cameras.new('Batterie, vue trois quarts')
    cam=place(bpy.data.objects.new(camdata.name,camdata),(2.94,2.78,2.05),col=REF)
    camdata.type='ORTHO'
    camdata.ortho_scale=2.40
    look(cam,(0,.383,.56))
    scene.camera=cam
    scene.render.engine='CYCLES'
    scene.cycles.samples=18
    scene.cycles.use_denoising=False
    scene.render.resolution_x=1250
    scene.render.resolution_y=1000
    scene.render.resolution_percentage=100
    scene.render.image_settings.file_format='JPEG'
    scene.render.image_settings.quality=94
    scene.world=bpy.data.worlds.new('Atelier ardoise')
    scene.world.color=(.44,.44,.44)
    scene.view_settings.view_transform='AgX'
    scene.render.filepath=str(OUT/'Rockstar-1994-apercu.jpg')
    for screen in bpy.data.screens:
        for area in screen.areas:
            if area.type=='VIEW_3D':
                area.spaces.active.region_3d.view_distance=2.8
                area.spaces.active.region_3d.view_location=(0,.38,.61)
                area.spaces.active.region_3d.view_rotation=cam.rotation_euler.to_quaternion()
                area.spaces.active.clip_end=25
                area.spaces.active.shading.color_type='MATERIAL'
    audit()
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'Rockstar-1994.blend'),compress=True)
    if '--render' in sys.argv:bpy.ops.render.render(write_still=True)
else:
    audit()
    # BETA's static preview uses one primitive per material. The master keeps
    # the original part hierarchy for developing the playable rig later.
    view=collection('Aperçu BETA groupé par matériau')
    depsgraph=bpy.context.evaluated_depsgraph_get()
    batches={}
    for obj in tuple(scene.objects):
        if obj.type!='MESH':
            continue
        ev=obj.evaluated_get(depsgraph)
        matrix=ev.matrix_world
        data=ev.data
        local={}
        for face in data.polygons:
            mat=data.materials[face.material_index]
            vertices,faces=batches.setdefault(mat,([],[]))
            indices=local.setdefault(mat,{})
            polygon=[]
            for index in face.vertices:
                if index not in indices:
                    indices[index]=len(vertices)
                    vertices.append(matrix @ data.vertices[index].co)
                polygon.append(indices[index])
            faces.append(polygon)
    for mat,(vertices,faces) in batches.items():
        obj=mesh(mat.name,vertices,faces,mat,col=view)
        obj.select_set(True)
    bpy.ops.export_scene.gltf(filepath=str(OUT/'rockstar-1994.glb'),export_format='GLB',
                             export_animations=False,use_selection=True)
