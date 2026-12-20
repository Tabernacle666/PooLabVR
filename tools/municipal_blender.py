"""Blender 4.3 -b -t 6 --python tools/municipal_blender.py -- OUTPUT_DIRECTORY"""
import bpy, math, sys, os, bmesh, zipfile, json
from math import sin,cos,pi,radians as rad
from mathutils import Vector as V, Matrix as M
from pathlib import Path
out=Path(sys.argv[sys.argv.index('--')+1]);out.mkdir(exist_ok=True,parents=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene
materials=[]
def paint(name,color,metal=0,rough=.45,alpha=1):
    m=bpy.data.materials.new(name); c=[(i/255)**2.2 for i in bytes.fromhex(color)]
    m.use_nodes=True;b=m.node_tree.nodes.get('Principled BSDF')
    for k,v in [('Base Color',(*c,1)),('Metallic',metal),('Roughness',rough),('Alpha',alpha)]:b.inputs[k].default_value=v
    m.diffuse_color=(*c,alpha)
    if alpha<1:m.surface_render_method='BLENDED'
    materials.append(m);return len(materials)-1
gold=paint('Municipal amber','efa329',.22,.37);edge=paint('Safety yellow','ffbf42',.18)
dark=paint('Charcoal enamel','272c31',.25);rub=paint('Rubber','202125',0,.81)
tread=paint('Industrial R4','2b2a29',0,.78);iron=paint('Gunmetal','505456',.68)
rod=paint('Chromed rod','d5dcdf',.87,.18);ivory=paint('Ivory','eee5cd',.1)
red=paint('Vermilion','ca3826',.1);orange=paint('Amber lens','ff7c13',.18,.18)
lens=paint('Work lamp','fff3ce',.15,.21);seat=paint('Brown vinyl','614b3f',0,.61)
glass=paint('Cab glazing','92b4bd',.1,.12,.125);mat=paint('Floor mat','393533',0,.8)
mud=paint('Earth','896041',0,.95);brass=paint('Brass unions','b78c4e',.61);blue=paint('Coolant','288cae')
root=bpy.data.objects.new('MH_ROOT',None);scene.collection.objects.link(root)
nodes={};data={}
def group(name,loc=(0,0,0),angle=0,yaw=0):
    global obj,verts,faces,colors
    obj=bpy.data.objects.new(name,None);scene.collection.objects.link(obj);obj.parent=root
    obj.location=loc;obj.rotation_euler=(rad(angle),0,rad(yaw));nodes[name]=obj
    verts=[];faces=[];colors=[];data[name]=(verts,faces,colors)
def face(idxs,c):
    faces.append(idxs);colors.append(c)
def prism(poly,w,c,x=0):
    i=len(verts);n=len(poly)
    if sum(a*d-b*e for (a,b),(e,d) in zip(poly,poly[1:]+poly[:1]))<0:poly=poly[::-1]
    for side in (-1,1):verts.extend([(x+side*w*.5,y,z) for y,z in poly])
    face(tuple(reversed(range(i,i+n))),c);face(tuple(range(i+n,i+2*n)),c)
    for j in range(n):k=(j+1)%n;face((i+j,i+k,i+n+k,i+n+j),c)
def box(p,d,c,angle=0,yaw=0):
    x,y,z=[a/2 for a in d];i=len(verts)
    prism([(-y,-z),(y,-z),(y,z),(-y,z)],2*x,c)
    m=M.Rotation(rad(yaw),3,'Z')@M.Rotation(rad(angle),3,'X')
    for j in range(i,len(verts)):verts[j]=m@V(verts[j])+V(p)
def pipe(a,b,r,c,n=12,r2=None):
    a=V(a);b=V(b);v=(b-a).normalized();u=v.orthogonal().normalized();t=v.cross(u)
    i=len(verts)
    for p,rr in [(a,r),(b,r if r2 is None else r2)]:
        for j in range(n):
            h=j*2*pi/n;verts.append(p+rr*(cos(h)*u+sin(h)*t))
    for j in range(n):k=(j+1)%n;face((i+j,i+k,i+n+k,i+n+j),c)
    face(tuple(reversed(range(i,i+n))),c);face(tuple(range(i+n,i+2*n)),c)
def hose(path,r,c,n=9):
    for a,b in zip(path,path[1:]):pipe(a,b,r,c,n)
def pin(x,y,z,r,w,c=iron,n=20):pipe((x-w/2,y,z),(x+w/2,y,z),r,c,n)
def ring(p,R,r,c,axis=0,n=48):
    def point(t):
        a=list((R*cos(t),R*sin(t)));a.insert(axis,0);return V(p)+V(a)
    for j in range(n):pipe(point(j*2*pi/n),point((j+1)*2*pi/n),r,c,9)
def bolt(x,y,z,r=.023):pin(x,y,z,r,.032,rod,6)
def lamp(p,w=.185):
    x,y,z=p;s=1 if y>0 else -1
    box(p,(w,.117,.12),dark);box((x,y+s*.062,z),(w*.87,.018,.091),lens)
    for i in range(-3,4):box((x+i*w*.106,y+s*.073,z),(.004,.003,.083),ivory)
def spun(section,c,n=56):
    # Closed lathe section (axial position, radius). Keep shoulders continuous.
    i=len(verts);m=len(section)
    for j in range(n):
        a=2*pi*j/n
        verts.extend((x,r*cos(a),r*sin(a)) for x,r in section)
    for j in range(n):
        a=i+j*m;b=i+((j+1)%n)*m
        for k in range(m):
            l=(k+1)%m
            face((a+k,a+l,b+l,b+k),c)

def tyre(R,W,hole,steps):
    # R4 contact pitch and stagger are shared with the soil imprint.
    depth=.046 if R>.6 else .034
    D=R-hole
    side=[(.35,0),(.423,.015),(.448,.066),(.45,.11),(.465,.16),
          (.489,.28),(.50,.42),(.498,.52),(.485,.63),(.46,.73),
          (.423,.795),(.37,.839),(.30,.863)]
    half=[(w*W,hole+t*D) for w,t in side]+[(.18*W,R-depth-.004)]
    spun(half+[(0,R-depth)]+[(-x,r) for x,r in reversed(half)],rub,80)
    for s in (-1,1):
        for w,t in [(.45,.11),(.499,.40),(.49,.59)]:
            spun([(s*(W*w+.0035*cos(a*pi/3)),hole+t*D+.0035*sin(a*pi/3))
                  for a in range(6)],tread)
        for j in range(steps):
            h=2*pi*(j+.24*s)/steps
            i=len(verts)
            # Rounded shoulder, drafted sides and chamfered leading edges.
            for u,drop,width in [(0,.194,.62),(.07,.112,.91),(.18,.049,1),
                                 (.34,.013,1),(.65,.002,.95),(.96,0,.92),(1,.012,.78)]:
                x=s*W*(.488-.538*u)
                for dh,dr in [(-.215,-1.48),(.215,-1.48),(.172,-.14),
                              (.142,0),(-.142,0),(-.172,-.14)]:
                    t=h+(dh*width+.56*u+.035*sin(pi*u))*2*pi/steps
                    rr=R+dr*depth-drop*D
                    verts.append((x,rr*cos(t),rr*sin(t)))
            for k in range(6):
                for l in range(6):
                    a=i+6*k+l;b=i+6*k+(l+1)%6
                    face((a,b,b+6,a+6),tread)
            face(tuple(range(i,i+6)),tread);face(tuple(range(i+36,i+42)),tread)

def wheel(name,x,y,z,R,W,hole):
    group(name,(x,y,z));tyre(R,W,hole,22 if R>.6 else 18)
    s=1 if x>0 else -1
    # Rolled bead seats, recessed barrel and pressed steel dish.
    def turn(section,c):
        spun([(s*f*W,r*hole) for f,r in section],c)
    turn([(-.44,1.04),(-.415,1.07),(-.38,1.015),(.38,1.015),
          (.414,1.067),(.445,1.058),(.45,1.03),(.42,.99),(.397,.96),
          (.23,.954),(.18,.918),(.154,.86),(-.18,.86),(-.25,.948),
          (-.41,.96),(-.448,1.012)],gold)
    turn([(.06,.88),(.135,.88),(.145,.816),(.16,.77),(.2,.726),
          (.277,.678),(.324,.615),(.344,.56),(.344,.29),(.29,.29),
          (.29,.55),(.242,.616),(.112,.715),(.06,.79)],gold)
    turn([(.34,.33),(.365,.345),(.38,.32),(.38,.259),(.34,.259)],iron)
    pin(.16*s*W,0,0,.296*hole,.62*W,dark,48)
    pipe((s*.46*W,0,0),(s*.49*W,0,0),.284*hole,iron,48,.234*hole)
    pin(.49*s*W,0,0,.174*hole,.012,gold,32)
    for j in range(8):
        a=pi*j/4
        u=.458*hole*cos(a);v=.458*hole*sin(a)
        pin(s*(.344*W+.003),u,v,.085*hole,.008,iron,16)
        pin(s*(.344*W+.015),u,v,.066*hole,.023,rod,6)
    pipe((s*.26*W,0,.94*hole),(s*.32*W,0,.83*hole),.006,rub)
for s,t in [(-1,'L'),(1,'R')]:
    wheel('Rear'+t,s*.847,-1.03,.677,.70,.497,.3048)
    wheel('Front'+t,s*.826,1.14,.457,.477,.32,.2096)
group('Frame')
box((0,0,.665),(1.02,3.67,.403),dark)
for y,z in [(-1.03,.677),(1.14,.457)]:
    pin(0,y,z,.134,1.64,iron);pin(0,y,z,.24,.40,dark)
    ring((.212,y,z),.19,.018,iron)
    for s in (-1,1):
        pin(.67*s,y,z,.153,.2,dark);pin(.607*s,y,z,.173,.052,gold)
        pipe((.59*s,y+.15,z-.07),(.12*s,y+.15,z-.07),.029,rod)
pipe((0,-1.28,.58),(0,1.13,.49),.082,iron)
# tapered bonnet, removable side screens, radiator, counterweight and draw eyes
prism([(.24,.82),(1.84,.82),(1.94,1.39),(1.78,1.47),(.35,1.57)],1.015,gold)
box((0,1.918,1.122),(.965,.067,.52),dark,-9)
for k in range(17):box((0,1.943+.004*k,.89+.028*k),(.89,.034,.009),iron)
box((0,1.93,.695),(1.62,.36,.26),gold)
for s in (-1,1):
    x=s*.515
    box((x,1.14,1.24),(.026,1.34,.284),dark,-3)
    box((x+s*.015,1.144,1.145),(.022,1.34,.036),red,-3)
    for i in range(15):box((x+s*.018,.69+i*.069,1.28),(.019,.028,.104),iron,12)
    for y in [.54,1.68]:bolt(x+s*.016,y,1.33,.017)
    pin(.595*s,1.984,.69,.079,.095,iron);pin(.595*s,1.984,.69,.039,.11,dark)
    # box rails, pivot tower and running boards
    box((s*.641,-.10,.665),(.193,3.26,.205),gold)
    prism([(-.50,.70),(.56,.71),(.41,1.05),(.04,1.75),(-.235,1.73)],.136,gold,s*.665)
    for y,z in [(-.12,1.63),(.49,.76),(-.245,1.002)]:pin(s*.71,y,z,.093,.22,iron);bolt(s*.84,y,z,.038)
    for k in range(2):
        box((s*(.94+.07*k),-.072,.675-.24*k),(.285,.478,.023),iron)
        for i in range(8):box((s*(.94+.07*k),-.277+.058*i,.691-.24*k),(.262,.018,.012),dark)
    for y in (-.258,.113):
        box((s*.803,y,.647),(.193,.045,.047),iron)
        box((s*.887,y,.541),(.042,.045,.239),iron)
        box((s*.943,y,.416),(.158,.045,.032),iron)
        bolt(s*.912,y,.623,.014)
    # rear fenders
    prism([(-1.865,1.354),(-1.52,1.482),(-.625,1.482),(-.335,1.178),(-.356,1.16),(-.637,1.454),(-1.514,1.454),(-1.855,1.328)],.55,gold,s*.84)
    box((s*.855,-1.835,1.347),(.36,.099,.15),dark)
    box((s*.922,-1.888,1.35),(.163,.024,.097),red);box((s*.762,-1.888,1.35),(.117,.024,.097),orange)
    for y in [-1.47,-1.23,-.99,-.75]:bolt(s*1.113,y,1.468,.009)
# exhaust and precleaner, heat shield seams
pipe((.35,.79,1.5),(.35,.79,2.30),.071,dark,24)
for i in range(14):pipe((.35,.79,1.57+i*.044),(.35,.79,1.585+i*.044),.076,iron,24)
hose([(.35,.79,2.28),(.35,.79,2.74),(.35,.94,2.84)],.038,dark,20)
pipe((-.30,1.45,1.43),(-.30,1.45,1.89),.052,dark)
pipe((-.30,1.45,1.81),(-.30,1.45,1.956),.115,iron,24)
pipe((-.30,1.45,1.956),(-.30,1.45,2.019),.123,dark,24,.039)
cab_start=len(verts)
# ROPS with overhang, light cages, laminated windows
box((0,-.563,.995),(1.48,1.89,.155),dark)
box((0,-.57,1.082),(1.4,1.7,.03),mat)
for k in range(-13,14):box((k*.049,-.55,1.102),(.012,1.60,.009),rub)
for s in (-1,1):
    for y in (.313,-1.411):box((s*.735,y,1.985),(.069,.084,1.91),dark)
    box((s*.742,-.55,2.86),(.072,1.8,.086),dark)
    box((s*.742,-1.086,1.34),(.048,.61,.48),dark)
    box((s*.736,-1.095,2.2),(.012,.55,1.248),glass)
    box((s*.744,-.812,2.147),(.043,.045,1.45),dark)
    hose([(s*.767,.29,2.66),(s*.94,.33,2.715),(s*1.02,.33,2.526)],.019,dark)
    box((s*1.02,.33,2.526),(.17,.074,.314),dark,0,-s*16)
    box((s*1.02,.293,2.526),(.142,.028,.273),rod,0,-s*16)
    for y in [.403,-1.494]:lamp((s*.57,y,2.861))
# Shallow folded canopy with a drip edge, pressed ribs and inset headliner.
prism([(-1.501,2.91),(.412,2.91),(.404,2.96),(.29,2.99),
       (-1.36,2.99),(-1.495,2.96)],1.614,dark)
box((0,-.546,2.912),(1.638,1.934,.019),iron)
for i in range(-4,5):box((i*.154,-.55,2.994),(.026,1.591,.014),dark)
for y in (.325,-1.407):
    box((0,y,1.64),(1.514,.044,.046),dark)
    box((0,y,1.35),(1.412,.015,.511),glass)
box((0,.315,2.233),(1.415,.012,1.16),glass)
pipe((0,-.89,2.99),(0,-.89,3.075),.116,dark,24)
pipe((0,-.89,3.074),(0,-.89,3.226),.096,orange,32,.075)
# Narrow the upper glazing as one assembly, keeping hinge origins in place.
def cab_taper(start=0):
    for i in range(start,len(verts)):
        x,y,z=V(verts[i])+obj.location
        factor=min(1,max(0,(z-1.6)/1.28))
        verts[i]=V((x*(1-.077*factor),y,z))-obj.location
cab_taper(cab_start)
# dash, pedals, side pod, circular analog instruments and vents
box((0,.174,1.483),(.425,.287,.747),dark)
pipe((0,.185,1.41),(0,-.085,1.876),.048,iron)
for s in (-1,1):
    for j in range(2):
        x=s*(.24+j*.12)
        pipe((x,.185,1.12),(x,.065,1.28),.016,iron)
        box((x,.061,1.282),(.095,.134,.028),rub,-36)
        for i in range(-2,3):box((x,.05+i*.019,1.30-i*.014),(.095,.009,.013),iron,-36)
box((.556,-.46,1.334),(.28,.981,.451),mat)
box((.556,-.465,1.576),(.276,.982,.045),dark)
for i in range(6):
    y=-.14-.13*i
    for r,z,c in [(.058,1.608,iron),(.052,1.617,rub)]:
        pipe((.546,y,z-.01),(.546,y,z),r,c,32)
    for k in range(11):
        a=rad(30+24*k);box((.546+.043*cos(a),y+.043*sin(a),1.62),(.009,.003,.002),ivory,0,30+24*k)
    if i>=2:box((.546,y+.013,1.623),(.003,.052,.004),orange,0,41*i)
    box((.641,y,1.621),(.031,.034,.023),[red,orange,blue,ivory,red,orange][i])
for j in range(6):
    x=-.55+.22*j;box((x,.211,2.801),(.164,.102,.061),dark)
    for i in range(4):box((x,.156,2.783+i*.012),(.14,.012,.005),iron)
box((0,-1.297,1.316),(.59,.232,.38),dark)
for x in [-.21,-.071,.071,.21]:
    for j in range(4):box((x,-1.277,1.521+.021*j),(.082-.01*j,.09-.01*j,.018),rub)
group('Seat',(0,-.592,1.102))
pipe((0,0,0),(0,0,.254),.126,iron,28)
for i in range(5):box((0,0,.086+i*.034),(.392,.37,.023),rub)
box((0,0,.326),(.526,.518,.151),seat)
box((0,-.252,.622),(.527,.126,.504),seat,9)
for i in range(7):
    box((0,-.179-i*.01,.443+.067*i),(.486,.044,.049),mat,9)
    box((0,-.17+.06*i,.403),(.456,.047,.016),mat)
for s in [-1,1]:
    box((s*.291,-.16,.49),(.044,.06,.344),iron)
    box((s*.29,-.032,.669),(.071,.316,.063),mat)
    box((s*.272,.092,.382),(.041,.041,.042),red)
group('Steering',(0,-.085,1.876),30)
ring((0,0,0),.211,.018,rub,2)
for i in range(3):a=i*2*pi/3;pipe((0,0,0),(.204*cos(a),.204*sin(a),0),.015,iron)
pipe((0,0,-.037),(0,0,.037),.064,dark,20)
pipe((.19,0,0),(.19,0,.082),.027,mat)
for i in range(2):
    group('Needle'+str(i),(.546,-.14-i*.13,1.623));box((.016,0,0),(.046,.003,.003),orange)
for i,x in enumerate([-.21,-.071,.071,.21,.371]):
    group('Lever'+str(i),(x,-1.277 if i<4 else -.246,1.526 if i<4 else 1.19))
    h=.36 if i<4 else .61
    pipe((0,0,0),(0,0,h),.012,iron);pipe((0,0,h-.056),(0,0,h+.04),.032,rub,20)
    pipe((0,0,h+.04),(0,0,h+.045),.024,orange if i%2 else ivory)
for s,t in [(-1,'L'),(1,'R')]:
    group('Door'+t,(s*.768,.241,1.101))
    for y in [0,-1.008]:box((0,y,.859),(.039,.041,1.712),dark)
    for z in [.031,.533,1.69]:box((0,-.503,z),(.035,1.026,.039),dark)
    box((0,-.497,.271),(.018,.98,.475),dark)
    box((0,-.497,1.11),(.012,.99,1.137),glass)
    hose([(0,-.94,.61),(s*.069,-.94,.61),(s*.069,-.94,.847),(0,-.94,.847)],.015,iron)
    box((-s*.06,-.912,.702),(.12,.129,.054),dark)
    cab_taper()
group('Window',(0,-1.414,2.821))
box((0,0,-.588),(1.415,.013,1.125),glass)
for z in [0,-1.151]:box((0,0,z),(1.415,.048,.051),dark)
box((0,.064,-1.089),(.299,.064,.04),iron)
cab_taper()
group('Wiper',(0,.35,2.803))
pipe((0,0,0),(.207,0,-.782),.014,iron);pipe((.117,-.013,-.37),(.29,-.013,-1.083),.017,rub)
# Kinematics use local +Y forward, +Z up. Loader coupler and tool pitches
# are absolute relative to the chassis. The rear swing has its own frame.
def point(a,length,deg):
    return (a[0]+length*cos(rad(deg)),a[1]+length*sin(rad(deg)))
A=(-.12,1.63);B=point(A,2.93,-22);C=(-1.96,.86)
D=point(C,2.82,180-65);E=point(D,2.03,180+77)
group('Lift',(0,*A),-22)
for s in [-1,1]:
    x=s*.765
    prism([(-.131,-.084),(.03,-.155),(.73,-.156),(1.58,.055),(2.91,-.089),(3.015,-.031),(3,.096),(1.59,.323),(.665,.133),(-.106,.129)],.142,gold,x)
    prism([(.255,-.08),(.63,-.087),(1.54,.135),(1.5,.24),(.589,.058),(.255,.055)],.008,dark,x+s*.073)
    for y,z in [(0,0),(1.52,.12),(2.93,0),(1.78,.224)]:
        pin(x,y,z,.079,.197,iron);bolt(x+s*.104,y,z,.049)
    for dx in (-.035,.035):
        hose([(x+dx,.17,.156),(x+dx,.64,.156),(x+dx,1.57,.346),(x+dx,2.51,.184)],.014,iron)
    for y,z in [(.385,.154),(1.28,.298),(2.18,.246)]:box((x,y,z),(.148,.056,.037),dark)
pin(0,2.505,.051,.107,1.56,gold)
box((0,2.903,-.013),(1.606,.143,.23),dark)
def bucket(name,width,pos,angle,rear=False):
    group(name,pos,angle)
    if rear:
        poly=[(-.219,.125),(-.34,-.032),(-.36,-.414),(-.333,-.549),(-.256,-.674),(-.136,-.762),(-.006,-.808),(.12,-.82),(.49,-.82),(.35,-.62),(.117,.06)]
    else:poly=[(-.175,.598),(-.18,.12),(-.155,-.06),(-.104,-.181),(-.034,-.26),(.052,-.305),(.135,-.318),(.909,-.318),(.7,-.129),(.29,.427),(.258,.577)]
    shell=poly[:poly.index((.49,-.82) if rear else (.909,-.318))+1]
    for a,b in zip(shell,shell[1:]):
        dy=b[0]-a[0];dz=b[1]-a[1]
        box((0,(a[0]+b[0])*.5,(a[1]+b[1])*.5),(width,math.hypot(dy,dz)+.009,.018),iron,math.degrees(math.atan2(dz,dy)))
    for s in [-1,1]:
        prism(poly,.016,dark,s*(width/2-.008))
        # Wear runners follow the curved shell up the back of the bucket.
        for a,b in zip(shell[1:],shell[2:]):
            dy=b[0]-a[0];dz=b[1]-a[1];length=math.hypot(dy,dz)
            box((s*width*.348,(a[0]+b[0])*.5+.012*dz/length,(a[1]+b[1])*.5-.012*dy/length),
                (.056,length+.006,.014),iron,math.degrees(math.atan2(dz,dy)))
        prism([(-.172,.015),(-.161,.245),(.114,.21),(.127,-.123),(-.126,-.16)],.043,gold,s*(.173 if rear else .55))
    pin(0,0,0,.071,.485 if rear else 1.48,iron)
    d=.485 if rear else .899;h=-.819 if rear else -.32
    box((0,d,h),(width,.112,.036),rod)
    for j in range(4 if rear else 9):
        x=width*((j+.5)/(4 if rear else 9)-.5)
        prism([(d-.096,h+.068),(d+.172,h-.051),(d+.142,h-.083),(d-.125,h-.017)],.084,iron,x)
        pipe((x,d-.012,h+.014),(x,d-.012,h+.061),.016,rod,6)
    if not rear:
        box((0,.03,.583),(width,.51,.021),gold)
        for x in [-.79,-.33,.33,.79]:box((x,-.187,.256),(.065,.062,.69),dark)
bucket('Bucket',2.083,(0,*B),4)
bucket('Scoop',.61,(0,*E),-30,True)
group('FrontFill',(0,*B),4);box((0,.318,-.062),(1.92,.684,.473),mud)
group('RearFill',(0,*E),-30);box((0,.009,-.566),(.524,.438,.37),mud)
# pivots and stabilizers
group('Carrier',(0,*C));box((0,.13,.01),(1.641,.364,.433),dark)
for s in [-1,1]:
    box((s*.545,.01,.191),(.18,.33,.52),gold)
    pin(s*.641,.023,-.012,.11,.345,iron)
    for h in [-.125,.124]:bolt(s*.779,.04,h)
group('Swing',(0,*C))
pipe((0,0,-.35),(0,0,.549),.188,iron,32)
for z in [-.271,.392]:box((0,-.04,z),(.637,.433,.095),gold)
for s,t in [(-1,'L'),(1,'R')]:
    group('Leg'+t,(s*.696,-1.76,.829))
    # Outrigger built along +Z then swung outward about local Y.
    obj.rotation_euler.y=rad(s*13)
    box((0,0,.55),(.165,.198,1.117),gold)
    box((0,0,.80),(.183,.212,.097),dark)
    for z in [.04,.743,1.09]:pipe((0,-.136,z),(0,.136,z),.058,iron,20)
    group('Pad'+t,(s*.945,-1.76,1.9))
    box((0,0,0),(.466,.412,.084),dark);box((0,0,-.046),(.45,.39,.035),rub)
    for x in (-.124,.124):box((x,0,.074),(.054,.25,.128),gold)
# dogleg boom
group('Boom',(0,*C),-65)
prism([(.105,-.195),(-.27,-.16),(-1.15,.09),(-2.73,-.138),(-2.93,-.057),(-2.927,.107),(-1.12,.543),(-.085,.251)],.373,gold)
for s in [-1,1]:
    for y,z in [(0,0),(-1.182,.254),(-2.82,0),(-2.061,.195)]:
        pin(.187*s,y,z,.108,.071,iron);bolt(.235*s,y,z,.048)
    box((s*.192,-1.728,.174),(.012,1.236,.142),dark,14)
    for j in range(3):
        x=s*(.197+.013*j)
        hose([(x,-.15,.207+j*.029),(x,-1.12,.495+j*.027),(x,-2.526,.187+j*.026)],.012,iron)
    for y,z in [(-.49,.376),(-1.12,.531),(-1.86,.376),(-2.44,.25)]:box((s*.209,y,z),(.099,.04,.115),dark,13)
group('Dipper',(0,*D),77)
prism([(.317,.083),(.288,-.14),(-1.987,-.108),(-2.117,.063),(-1.876,.119),(-.186,.192)],.245,gold)
for y,z in [(0,0),(.232,0),(-1.63,0),(-2.03,0)]:
    pin(0,y,z,.082,.33,iron)
    for s in [-1,1]:bolt(s*.174,y,z,.035)
for x in [-.048,.048]:pipe((x,-.15,.217),(x,-1.795,.155),.013,iron)
# detached angled blade and box scraper replace the complete tool groups
group('Plow',(4,2.65,.41))
for j in range(9):
    a=-.67+j*.15
    box((0,.76-.49*cos(a),.08+.59*sin(a)),(2.55,.065,.108),gold,-a*180/pi)
box((0,.396,-.332),(2.59,.102,.152),iron)
for x in [-1.22,-.9,-.55,0,.55,.9,1.22]:
    box((x,.185,.033),(.046,.135,.67),dark)
    pipe((x,.43,-.303),(x,.466,-.303),.025,rod,6)
for x in [-1.247,1.247]:pipe((x,.34,.365),(x,.34,.984),.014,orange)
for s in [-1,1]:pipe((s*.66,0,0),(s*1.08,.245,0),.052,iron)
pin(0,0,0,.09,1.61,dark)
group('Grader',(4,-2.39,.42))
box((0,-.36,-.055),(2.202,.119,.588),gold)
box((0,-.306,-.33),(2.23,.075,.132),iron)
for s in [-1,1]:
    box((s*1.076,.031,-.107),(.065,.858,.562),gold)
    pipe((s*.91,-.343,.18),(s*.32,.444,.234),.055,iron)
box((0,.292,.11),(2.149,.114,.142),dark)
for x in [-.93,-.62,-.31,0,.31,.62,.93]:
    box((x,.294,-.067),(.053,.101,.597),iron,7)
    box((x,.358,-.359),(.075,.18,.069),rod,18)
# Each barrel and rod pivots at its own end. Two short flexible feeds per circuit.
def span(name,a,b,r,c,kind=0):
    group(name,a);v=V(b)-V(a);obj.rotation_euler=v.to_track_quat('Z','Y').to_euler()
    obj.scale.z=v.length
    pipe((0,0,0),(0,0,1),r,c,16 if kind else 8)
    if kind:
        for f in [.031,.934]:pipe((0,0,f),(0,0,f+.046),r*1.19,iron,18)
        pin(0,0,0,.076,.173,dark)
        for s in [-1,1]:bolt(.092*s,0,0,.035)
        if kind==1:
            pipe((.073,0,.095),(.073,0,.886),.011,iron)
            for f in [.093,.887]:pipe((.045,0,f),(.106,0,f),.02,brass,6)
def ram(i,a,b):
    a=V(a);b=V(b);u=b-a
    span('Tube'+str(i),a,a+u*.59,.063,gold,1)
    span('Rod'+str(i),b,b-u*.52,.037,rod,2)
    for side in [0,1]:
        p=a+V((.083,.04*side,0))
        for j in range(4):
            t=(j+1)/4;q=a+u*(.46*t)+V((.083+.088*sin(t*pi),.04*side,-.124*sin(pi*t)))
            span('Line%d_%d_%d'%(i,side,j),p,q,.014,rub);p=q
def at(p,y,z,deg):
    a=rad(deg);return (p[0]+y*cos(a)-z*sin(a),p[1]+y*sin(a)+z*cos(a))
for i,s in enumerate([-1,1]):
    ram(i,(s*.649,.458,.731),(s*.649,*at(A,1.56,.137,-22)))
    ram(2+i,(s*.602,*at(A,1.71,.301,-22)),(s*.602,*at(B,.092,.471,4)))
    ram(4+i,(s*.435,-1.77,1.219),(s*.86,-1.76,1.55))
ram(6,(0,-1.93,.463),(0,*at(C,-1.27,.037,-65)))
ram(7,(0,*at(C,-1.31,.562,-65)),(0,*at(D,.304,.12,77)))
ram(8,(0,*at(D,-.465,-.208,77)),(0,*at(E,-.33,-.141,-30)))
# Batch by moving body, preserving materials. Export bevels on wide plates.
for name,(v,f,cols) in data.items():
    mesh=bpy.data.meshes.new(name);mesh.from_pydata(v,[],f)
    used=sorted(set(cols))
    for k in used:mesh.materials.append(materials[k])
    for polygon,i in zip(mesh.polygons,cols):polygon.material_index=used.index(i)
    bm=bmesh.new();bm.from_mesh(mesh);bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    if name in ('RearL','RearR','FrontL','FrontR'):
        for f in bm.faces:f.smooth=True
        for e in bm.edges:e.smooth=e.calc_face_angle(3.14)<.54
    bm.to_mesh(mesh);bm.free()
    ob=bpy.data.objects.new(name+'_mesh',mesh);scene.collection.objects.link(ob);ob.parent=nodes[name]
    if name in ('Seat','Boom','Dipper','Bucket','Scoop','Frame','Lift','Grader','Plow','DoorL','DoorR'):
        b=ob.modifiers.new('Rounded cast edges','BEVEL');b.width=.018 if name=='Seat' else .006;b.segments=2;b.limit_method='ANGLE';b.angle_limit=.666;b.use_clamp_overlap=False
        b.harden_normals=True
bpy.context.view_layer.update()
bpy.ops.export_scene.gltf(filepath=str(out/'municipal.glb'),export_apply=True,export_animations=False,export_texcoords=False,export_yup=True,export_cameras=False,export_lights=False,export_extras=False)
bpy.ops.wm.save_as_mainfile(filepath=str(out/'Municipale-1992.blend'),compress=True)
with zipfile.ZipFile(out/'Municipal-1992.zip','w',compression=zipfile.ZIP_DEFLATED,compresslevel=9) as archive:
    archive.write(out/'municipal.glb','municipal.glb')
