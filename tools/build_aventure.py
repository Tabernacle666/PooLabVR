"""Rebuild the unbranded SWB rig in metres. Python 3 + numpy, offline only.
Local coordinates are right, up, forward. glTF mirrors forward at export.
Every name used by the runtime denotes a pivot, never a draw-call index.
"""
import json, struct, io, hashlib, tarfile
from collections import defaultdict
from math import sin,cos,pi,tau,sqrt
from pathlib import Path
import numpy as np
V=np.asarray
X,Y,Z=np.eye(3)
O=X*0
def unit(a):return a/np.linalg.norm(a)
def frame(axis):
    a=unit(axis)
    u=unit(np.cross(a,Y if abs(a[1])<.9 else Z))
    return u,np.cross(a,u),a
def rotate(a,b,t):return a*cos(t)+b*sin(t)
g=dict(asset=dict(version='2.0',generator='OASIS / Aventure'),scenes=[dict(nodes=[0])],scene=0,
       nodes=[],materials=[],meshes=[],accessors=[],bufferViews=[])
mesh=defaultdict(lambda:defaultdict(list))
nodes={}
piv={}
def node(name,at=O,parent='Frame'):
    global cur
    cur=name
    assert name not in nodes
    nodes[name]=len(g['nodes'])
    piv[name]=V(at)
    if parent:g['nodes'][nodes[parent]].setdefault('children',[]).append(nodes[name])
    g['nodes'].append(dict(name=name,translation=((V(at)-piv.get(parent,O))*[1,1,-1]).tolist()))
def use(name):
    global cur
    cur=name
def paint(name,rgb,rough,metal=0.,alpha=1.,glow=0.):
    color=[(v/255)**2.2 for v in bytes.fromhex(rgb)]
    g['materials'].append(dict(name=name,pbrMetallicRoughness=dict(baseColorFactor=color+[alpha],roughnessFactor=rough,
        metallicFactor=metal),emissiveFactor=[glow*c for c in color],doubleSided=True,alphaMode='BLEND' if alpha<1 else 'OPAQUE'))
    return len(g['materials'])-1
cream=paint('Ivory','d9c699',.38,.17)
edge=paint('Fold','b29c74',.52,.2)
black=paint('Enamel','252527',.34,.57)
steel=paint('Galvanised','9b9b91',.36,.77)
nickel=paint('Nickel','dfded4',.2,.83)
iron=paint('Cast','474340',.56,.62)
dark=paint('Void','101113',.94)
rub=paint('Sidewall','302e2d',.79)
lug=paint('Rubber','242321',.84)
wear=paint('Lug face','423c36',.91)
vinyl=paint('Vinyl','373738',.62)
canvas=paint('Duck','af9064',.92)
cord=paint('Binding','d0b68d',.81)
glass=paint('Laminated','90b4bc',.1,.1,.145)
lamp=paint('Fluted','dedace',.14,.47)
red=paint('Lens','bb2615',.25,.2,1,.16)
orange=paint('Turn','f88615',.25,.31,1,.21)
white=paint('Scale','eee7cf',.45,0,1,.12)
def add(m,p,f,n=None):
    mesh[cur][m].append((V(p)-piv[cur],V(f),n))
def quad(m,a,b,c,d):
    add(m,[a,b,c,d],[[0,1,2],[0,2,3]])
def box(m,p,size,basis=(X,Y,Z)):
    a,b,c=V(size)[:,None]*V(basis)*.5
    for i,j,k in [(a,b,c),(b,c,a),(c,a,b)]:
        for s in [-1,1]:
            q=V(p)+s*k
            quad(m,q-i-s*j,q+i-s*j,q+i+s*j,q-i+s*j)
def grid(m,A,wrap=False):
    A=V(A);h,w,_=A.shape
    a=np.arange((h-1)*w).reshape(-1,w)
    b=np.roll(a,-1,axis=1)
    if not wrap:a,b=a[:,:-1],b[:,:-1]
    f=np.stack([a,b,b+w,a,b+w,a+w],axis=-1).reshape(-1,3)
    add(m,A.reshape(-1,3),f)
def lathe(m,p,axis,path,n=32):
    u,v,k=frame(axis)
    t=np.arange(n)*tau/n
    r=np.cos(t[:,None])*u+np.sin(t[:,None])*v
    grid(m,[p+z*k+w*r for z,w in path],True)
def cyl(m,p,axis,r,l,n=24):
    lathe(m,p,axis,[(-l/2,.0001),(-l/2,r),(-l*.44,r),(l*.44,r),(l/2,r),(l/2,.0001)],n)
def rod(m,a,b,r,n=12):
    a,b=V(a),V(b)
    cyl(m,(a+b)*.5,b-a,r,np.linalg.norm(a-b),n)
def pipe(m,ps,r,n=10):
    for a,b in zip(ps,ps[1:]):rod(m,a,b,r,n)
def ring(m,p,axis,r,w,n=48):
    lathe(m,p,axis,[(sin(t)*w,r+cos(t)*w) for t in np.linspace(0,tau,11)],n)
def pad(m,p,size,r=.02,basis=(X,Y,Z)):
    # Upholstery and radiused pressed panels, rounded on all twelve edges.
    size=V(size)*.5
    r=min(r,min(size)*.9)
    for i in range(3):
        u,v,w=np.roll(np.eye(3),-i-1,axis=0)
        for s in (-1,1):
            def span(a):
                l=a@size
                return [-l,-l+.32*r,-l+r,l-r,l-.32*r,l]
            def fillet(q):
                b=np.clip(q,r-size,size-r)
                return V(p)+(b+r*unit(q-b))@V(basis)
            grid(m,[[fillet(w*s*size[i]+x*u+y*v*s) for x in span(u)] for y in span(v)])
def fastener(p,axis,r=.008):
    cyl(steel,p,axis,r*1.45,r*.48,12)
    cyl(nickel,V(p)+axis*r*.48,axis,r,r,6)
def arc(t):return Y*cos(t)+Z*sin(t)
node('Frame',O,None)
# Four independent running gears, 35.3 x 13.2 section, 15 x 8.5 rim.
for i in range(5):
    s=1 if i%2 else -1
    a=s*X if i<4 else -Z
    u=Y;v=np.cross(a,u)
    p=V([s*.776,.423,1.18 if i<2 else -1.18]) if i<4 else V([0,1.149,-2.081])
    node('Hub%d'%i,p)
    node('Wheel%d'%i,p,'Hub%d'%i)
    lathe(rub,p,a,[(-.111,.186),(-.123,.204),(-.142,.226),(-.16,.27),(-.165,.324),
        (-.157,.365),(-.146,.404),(-.13,.421),(-.09,.427),(0,.4293),(.09,.427),(.13,.421),(.146,.404),
        (.157,.365),(.165,.324),(.16,.27),(.142,.226),(.123,.204),(.111,.186)],144)
    for j in range(2):
        ax=a*(1-2*j)
        for w,r in [(.13,.21),(.145,.236),(.161,.279),(.165,.31),(.163,.346),(.159,.361)]:
            ring(lug,p+w*ax,ax,r,.0016,96)
    # Alternating three-stage cross bars and hooked shoulders with drafted,
    # chamfered crowns. Each side reaches beyond centre on every third bar.
    for j in range(36):
        for k in [-1,1]:
            stage=(j+(k==1))%3
            t=tau*j/36+k*.023
            start=[-.042,.043,.078][stage]
            def tooth(x,r,offset):
                t1=t+k*(.045*(x-start)/.18+.044*max(0,(x-.089)/.06))+offset
                return p+k*x*a+r*rotate(u,v,t1)
            profile=[(start,.4483),(.087,.447),(.114,.444),(.141,.435),(.157,.408),(.166,[.372,.394,.364][stage])]
            rows=[]
            for x,r in profile:
                h=[.055,.041,.05][stage]*(1.-.20*x/.16)
                rows.append([tooth(x,r+dr,off*h) for dr,off in [(-.031,-1.32),(-.003,-1),(0,-.83),(0,.83),(-.003,1),(-.031,1.32)]])
            if k==1:rows.reverse()
            grid(lug,[row[:3] for row in rows])
            grid(wear,[row[2:4] for row in rows])
            grid(lug,[row[3:] for row in rows])
            for seg in [rows[0],rows[-1]]:
                add(lug,seg,[[0,1,2],[0,2,3],[0,3,4],[0,4,5]])
            if stage==0:
                radial=rotate(u,v,t);along=np.cross(a,radial)
                box(lug,p+.164*k*a+.343*radial,(.004,.022,.008),(a,radial,along))
    # Rolled lips, drop well, stamped dish, through-holes in the steel web.
    lathe(black,p,a,[(-.117,.193),(-.113,.202),(-.108,.203),(-.105,.19),(-.055,.186),
          (-.038,.167),(.02,.165),(.035,.181),(.104,.187),(.108,.201),(.116,.202),(.118,.197),(.11,.181),
          (.024,.175),(.015,.16),(-.04,.162),(-.061,.178),(-.115,.187),(-.117,.193)],96)
    ring(iron,p+.115*a,a,.2,.0021,96)
    lathe(black,p,a,[(.003,.107),(.027,.095),(.038,.081),(.036,.057),(.024,.05)],72)
    for j in range(10):
        t=tau*j/10
        rad=rotate(u,v,t);tan=np.cross(a,rad)
        pts=[]
        for l in range(33):
            angle=tau*l/32
            d=cos(angle)*rad+sin(angle)*tan
            hole=p+rad*.136+d*.026
            # Map a round aperture to its enclosing annular sector.
            h=cos(angle)/max(abs(cos(angle)),abs(sin(angle)))
            w=sin(angle)/max(abs(cos(angle)),abs(sin(angle)))
            outer=p+rotate(rad,tan,w*pi/10)*(.136+h*.031)
            pts.append([hole-a*.009,hole+a*.001,hole+a*.004+d*.003,outer+a*.004])
        grid(black,pts)
    cyl(iron,p,a,.059,.112)
    cyl(black,p+.063*a,a,.047,.041)
    cyl(iron,p+.086*a,a,.031,.012)
    ring(black,p+.093*a,a,.028,.003)
    for j in range(5):
        radial=rotate(u,v,tau*j/5+.31)
        q=p+.08255*radial+.042*a
        cyl(steel,q,a,.019,.008)
        cyl(iron,q+.014*a,a,.016,.023,6)
        cyl(steel,q+.028*a,a,.009,.009)
        fastener(p+.039*radial+.085*a,a,.006)
    rod(lug,p+.162*u+.042*a,p+.159*u+.088*a,.005)
    if i==4:
        use('Hub4')
        for dx in [-.174,.174]:
            rod(iron,p+X*dx+Z*.251,p+Z*.081,.022)
            box(steel,p+X*dx+Z*.244,(.063,.176,.021))
            for dy in [-.066,.066]:fastener(p+X*dx+Y*dy+Z*.225,-Z)
        continue
    use('Hub%d'%i)
    cyl(steel,p-.085*a,a,.149,.017,64)
    cyl(iron,p-.122*a,a,.075,.087)
    box(iron,p-.094*a+.119*Z,(.061,.116,.063))
    use('Frame')
    # Spring and telescoping damper endpoints ride on the axle.
    q=p-.26*a
    node('Spring%d'%i,q)
    pipe(iron,[q+.094*rotate(X,Z,t)+Y*(.31*t/(tau*7)) for t in np.linspace(0,tau*7,113)],.010,7)
    cyl(black,q,Y,.115,.025)
    cyl(steel,q+.16*Y,Y,.014,.32)
    cyl(iron,q+.226*Y,Y,.034,.18)
for i in range(2):
    z=1.18*(-1)**i
    off=.20 if i==0 else -.17
    p=V([0,.423,z])
    node('Axle%d'%i,p)
    cyl(iron,p,X,.049,1.45)
    q=p+X*off
    lathe(iron,q,Z,[(-.19,.048),(-.145,.117),(-.095,.162),(-.063,.182),(.053,.181),(.117,.144),(.16,.082),(.17,.026)],40)
    ring(steel,q+.06*Z,Z,.18,.009)
    for j in range(12):fastener(q+.072*Z+.163*rotate(X,Y,tau*j/12),Z)
    for s in [-1,1]:
        rod(iron,p+X*s*.54,p+X*s*.41+Y*.11-Z*.91*(-1)**i,.032)
    if not i:
        rod(iron,p-X*.56-Z*.104,p+X*.56-Z*.104,.018)
        rod(iron,p-X*.51,p+X*.46+Y*.19,.022)
    else:
        for s in (-1,1):rod(iron,p+Y*.13,p+X*s*.34+Z*.67+Y*.28,.025)
    node('Shaft%d'%i,q)
    end=V([.04,.58,.05])
    rod(iron,q,end,.036)
    for a in (.19,.78):cyl(black,q+(end-q)*a,end-q,.054,.097)
use('Frame')
for s in [-1,1]:
    rail=[(-1.815,.695),(-1.42,.77),(-.927,.77),(-.65,.59),(.69,.59),(.992,.767),(1.50,.767),(1.803,.617)]
    for (z,y),(zz,yy) in zip(rail,rail[1:]):
        d=unit(V([0,yy-y,zz-z]))
        box(iron,(s*.378,(y+yy)/2,(z+zz)/2),(.09,.144,sqrt((y-yy)**2+(zz-z)**2)+.012),(X,np.cross(d,X),d))
    for z in (-1.18,1.18):
        box(black,(s*.463,.757,z),(.265,.093,.273))
    box(iron,(s*.62,.625,-.063),(.37,.189,1.049))
for z in (-1.805,-.79,.105,.65,1.69):box(iron,(0,.619,z),(.91,.125,.076))
# Transfer case, ribbed alloy gearbox, engine and indirect plumbing.
cyl(iron,(.04,.62,.22),Z,.154,.72)
for j in range(11):ring(steel,(.04,.62,.09+.044*j),Z,.151,.005)
pad(iron,(.09,.61,-.052),(.37,.34,.26))
pad(iron,(0,.872,1.086),(.416,.526,.73))
pad(steel,(0,1.176,1.085),(.288,.117,.687))
pad(black,(0,1.238,1.086),(.216,.046,.585))
cyl(black,(.06,1.278,1.27),Y,.035,.031)
for j in range(4):
    z=.872+j*.141
    cyl(steel,(.174,1.18,z),Y,.021,.081,6)
    pipe(nickel,[(.206,1.01,1.36-j*.024),(.256,1.204,1.36-j*.024),(.239,1.244,z),(.174,1.217,z)],.004)
    pipe(iron,[(-.188,1.1,z),(-.302,1.066,z),(-.317,1.014,1.054)],.028)
ring(steel,(-.314,1.,1.087),X,.091,.037)
cyl(iron,(-.314,1.,1.087),X,.07,.14)
pipe(black,[(-.36,1.066,1.102),(-.42,1.221,1.21),(-.42,1.238,1.55),(-.32,1.15,1.61)],.039)
cyl(black,(.384,1.11,1.1),Z,.11,.41)
for z in (.966,1.23):ring(steel,(.384,1.11,z),Z,.111,.006)
pad(black,(0,.994,1.583),(.929,.597,.081))
for j in range(39):box(iron,(-.446+j*.023,1.,1.628),(.006,.516,.006))
for x,y,r in [(0,.9,.113),(.172,1.075,.056),(-.136,1.116,.06)]:
    cyl(iron,(x,y,1.482),Z,r,.051)
    ring(lug,(x,y,1.501),Z,r,.009)
pipe(iron,[(-.32,1.,1.03),(-.275,.562,.64),(-.252,.452,.29),(-.25,.462,-.76),(-.266,.697,-1.18),(-.24,.51,-1.703),(-.49,.50,-1.883)],.032)
cyl(iron,(-.25,.47,-.59),Z,.078,.529)
# Aluminium wings, open wheel wells and rubber eyebrow mouldings.
def arch(s,z,lo,hi,top):
    r=.546
    # Upright lower flanks and a round crown. Entire cavity stays open.
    pts=[(z-r,.531)]+[(z-r*cos(t),.626+.461*sin(t)) for t in np.linspace(0,pi,37)]+[(z+r,.531)]
    for (a,h),(b,k) in zip([(lo,.531)]+pts,pts+[(hi,.531)]):
        if b<=a:continue
        for w in [.798,.819]:
            q=[(s*w,h,a),(s*w,top,a),(s*w,top,b),(s*w,k,b)]
            quad(cream,*q[::s])
        quad(edge,(s*.798,h,a),(s*.819,h,a),(s*.819,k,b),(s*.798,k,b))
    # Returns and liners, including the rear bulkhead of the wheel well.
    for (a,h),(b,k) in zip(pts,pts[1:]):
        quad(iron,(s*.796,h,a),(s*.796,k,b),(s*.495,k,b),(s*.495,h,a))
        quad(dark,(s*.494,h,a),(s*.494,k,b),(s*.494,.654,b),(s*.494,.654,a))
    rows=[]
    for j,(a,h) in enumerate(pts):
        t=max(0,min(pi,(j-1)*pi/36))
        rows.append([V([s*w,h+d*sin(t),a-d*cos(t)]) for w,d in [(.791,.047),(.823,.057),(.883,.033),(.897,.01),(.894,-.003),(.805,-.009)]])
    grid(vinyl,rows[::s])
for s in [-1,1]:
    arch(s,1.18,.528,1.793,1.289)
    arch(s,-1.18,-1.809,-.504,1.259)
    pad(cream,(s*.677,1.288,1.165),(.289,.049,1.252))
    pad(cream,(s*.683,1.016,1.776),(.273,.539,.042))
    box(cream,(s*.661,1.097,-1.16),(.298,.04,1.21))
    box(cream,(s*.515,.958,-1.16),(.019,.309,1.21))
    box(steel,(s*.805,1.267,-1.156),(.047,.037,1.306))
    for z in np.linspace(-1.76,-.559,17):fastener((s*.825,1.238,z),s*X,.0037)
    for z in (-1.694,-1.37,-1.022,-.664):
        rod(iron,(s*.835,1.172,z),(s*.851,1.201,z),.005)
    # Paired lamp housings with concentric chrome bezels and glass fluting.
    p=V([s*.645,1.058,1.805])
    pad(black,p,(.238,.289,.031))
    cyl(iron,p+.017*Z,Z,.108,.015,48)
    ring(nickel,p+.031*Z,Z,.092,.006)
    lathe(lamp,p,Z,[(.03,.088),(.048,.076),(.058,.041),(.059,.001)],56)
    for k in range(-7,8):
        l=sqrt(.082**2-(.011*k)**2)
        rod(steel,p+Z*(.059-.00022*k*k)+X*k*.011-Y*l*.82,p+Z*(.059-.00022*k*k)+X*k*.011+Y*l*.82,.0012,6)
    for h,m in [(1.175,orange),(.972,lamp)]:
        q=V([s*.779,h,1.803])
        cyl(black,q,Z,.041,.029)
        cyl(m,q+.02*Z,Z,.034,.031)
        ring(steel,q+.029*Z,Z,.035,.002)
    box(cream,(s*.697,.91,-1.791),(.25,.699,.035))
    for h,m in [(1.192,orange),(1.063,red),(.839,lamp)]:
        p=V([s*.74,h,-1.831])
        cyl(black,p,Z,.046,.032)
        cyl(m,p-.018*Z,Z,.038,.034)
        ring(iron,p-.032*Z,Z,.032,.003)
    for z in (-1.75,.021):
        box(lug,(s*.711,.412,z if z<0 else .612),(.326,.385,.016))
    box(black,(s*.77,.571,-.014),(.077,.077,1.079))
    box(cream,(s*.806,.621,0),(.035,.098,1.025))
    for z in (-.439,.432):box(iron,(s*.566,.562,z),(.445,.056,.056))
    for z in (-1.792,-.549):
        box(steel,(s*.82,1.032,z),(.013,.475,.035))
        for y in (.88,1.09,1.239):fastener((s*.83,y,z),s*X,.005)
# Rear body, ribbed bed, hinged tailgate.
box(cream,(0,.814,-1.132),(1.052,.048,1.307))
for x in np.linspace(-.462,.462,13):box(edge,(x,.844,-1.138),(.019,.012,1.223))
box(cream,(0,1.016,-.527),(1.613,.463,.041))
box(steel,(0,1.253,-.531),(1.628,.04,.05))
box(cream,(0,1.024,-1.792),(1.174,.465,.044))
for y in (.833,1.242):box(steel,(0,y,-1.823),(1.215,.043,.027))
for s in (-1,1):
    box(cream,(s*.473,1.018,-1.82),(.062,.38,.025))
    cyl(iron,(s*.473,.835,-1.852),X,.018,.141)
    fastener((s*.47,.89,-1.843),-Z,.012)
    box(steel,(s*.562,1.164,-1.843),(.113,.038,.023))
    box(black,(s*.569,.638,-1.84),(.441,.121,.07))
    for x in (.418,.484,.715):fastener((s*x,.652,-1.885),-Z,.011)
box(black,(0,.641,1.814),(1.786,.123,.092))
for s in (-1,1):
    for x in (.354,.419):fastener((s*x,.643,1.864),Z,.012)
    ring(iron,(s*.392,.548,1.829),X,.046,.012)
box(dark,(0,1.014,1.699),(1.067,.586,.021))
for y in np.linspace(.761,1.274,9):pad(black,(0,y,1.75),(1.093,.028,.069),.007)
for x in np.linspace(-.48,.48,17):box(iron,(x,1.027,1.719),(.009,.535,.012))
node('Bonnet',(0,1.325,.549))
pad(cream,(0,1.307,1.143),(1.055,.075,1.157),.024)
pad(cream,(0,1.348,1.125),(.894,.036,1.09),.017)
for s in (-1,1):
    box(iron,(s*.383,1.361,.624),(.064,.022,.145))
    cyl(steel,(s*.383,1.368,.56),X,.021,.098)
    cyl(lug,(s*.489,1.389,1.045),Y,.018,.079)
    for x in (.267,.312):
        cyl(iron,(s*x,1.371,.722),Y,.009,.011)
    pad(black,(s*.665,1.315,.863),(.162,.019,.256))
    for j in range(12):
        box(iron,(s*.665,1.325,.759+j*.019),(.138,.007,.006))
use('Frame')
# Footwell, two-part doors, exposed hinges, mirror stalks.
box(iron,(0,.687,.025),(1.56,.05,1.15))
box(cream,(0,1.068,.535),(1.612,.721,.059))
pad(cream,(0,1.367,.539),(1.64,.171,.114))
pad(lug,(0,.821,.18),(.359,.307,.763))
for s in (-1,1):
    box(lug,(s*.473,.718,.228),(.529,.018,.474))
    for j in range(10):box(vinyl,(s*(.257+.045*j),.73,.215),(.006,.006,.428))
    for y in (.741,1.173):
        cyl(steel,(s*.841,y,.511),Y,.013,.054)
        for z in (.466,.556):
            box(steel,(s*.828,y,z),(.014,.048,.09))
            for dz in (-.024,.024):fastener((s*.838,y,z+dz),s*X,.006)
    pad(cream,(s*.8,.958,.001),(.049,.585,1.003),.011)
    pad(vinyl,(s*.769,1.012,0),(.031,.401,.972))
    pad(black,(s*.807,1.261,.003),(.062,.043,1.008))
    box(black,(s*.832,1.131,-.374),(.016,.091,.149))
    rod(iron,(s*.848,1.136,-.425),(s*.848,1.136,-.318),.012)
    pipe(black,[(s*.846,1.169,.508),(s*.928,1.244,.55),(s*.991,1.491,.541)],.014)
    pad(black,(s*.991,1.509,.552),(.158,.232,.055))
    pad(nickel,(s*.991,1.509,.522),(.143,.215,.012))
    # Twin padded seats with seam piping and sliders.
    x=s*.392
    pad(iron,(x,.793,-.24),(.537,.173,.506))
    pad(vinyl,(x,.919,-.205),(.5,.122,.512),.057)
    back=unit(Y-.12*Z);normal=np.cross(X,back)
    pad(vinyl,(x,1.185,-.427),(.5,.544,.103),.05,(X,back,normal))
    pad(vinyl,(x,1.538,-.47),(.314,.159,.105),.045)
    for sign in (-1,1):
        rod(steel,(x+.09*sign,1.418,-.452),(x+.09*sign,1.514,-.466),.008)
        pad(vinyl,(x+.212*sign,.974,-.203),(.075,.088,.477))
        pad(vinyl,(x+.212*sign,1.194,-.398),(.077,.48,.12),.035,(X,back,normal))
        box(iron,(x+.19*sign,.866,-.211),(.033,.033,.511))
    for j in range(6):
        xx=x+(j-2.5)*.059
        pad(vinyl,(xx,.981,-.187),(.055,.024,.371),.01)
        pad(vinyl,(xx,1.19,-.371),(.055,.423,.023),.01,(X,back,normal))
    pad(black,(s*.394,1.381,.605),(.571,.097,.016))
    pad(cream,(s*.394,1.397,.623),(.581,.072,.02))
    cyl(iron,(s*.691,1.453,.542),X,.024,.116)
    fastener((s*.752,1.453,.542),s*X,.014)
    for z in (.73,1.121):fastener((s*.669,1.316,z),Y,.005)
node('Screen',(0,1.453,.542))
box(glass,(0,1.703,.542),(1.505,.474,.008))
for s in (-1,1):
    for m,w,b in [(lug,.045,.751),(cream,.035,.779)]:
        box(m,(s*b,1.705,.542),(w,.54,.039))
    for m,d,w in [(cream,.249,.038),(lug,.226,.016)]:
        box(m,(0,1.704+s*d,.542),(1.549,w,.041))
    node('Wiper'+str(int(s>0)),(s*.37,1.464,.575),'Screen')
    cyl(steel,(s*.37,1.464,.578),Z,.016,.026)
    rod(black,(s*.37,1.464,.59),(s*.37-.209,1.536,.589),.007)
    box(lug,(s*.37-.202,1.536,.57),(.291,.014,.014))
    use('Screen')
node('Hood',(0,1.259,-1.774))
for z in [-1.739,-.579,.36]:
    pipe(steel,[(-.772,1.25,z),(-.772,1.875,z),(-.696,1.957,z),(0,1.989,z),(.696,1.957,z),(.772,1.875,z),(.772,1.25,z)],.017)
for s in (-1,1):
    for j in range(14):
        a=-1.805+j*.155;b=a+.155
        def top(z,x):return (s*x,1.999-.054*(x/.811)**2+.009*cos((z+.561)*5.7),z)
        for k in range(5):
            l=.162*k;r=l+.162
            quad(canvas,top(a,l),top(b,l),top(b,r),top(a,r))
        rod(cord,top(a,.806),top(b,.806),.012)
    cyl(canvas,(s*.795,1.887,-1.167),Z,.054,1.24)
    for z in [-1.694,-1.195,-.671]:ring(edge,(s*.795,1.887,z),Z,.055,.006)
    box(canvas,(s*.787,1.591,-1.759),(.035,.658,.09))
    box(canvas,(s*.787,1.591,-.558),(.035,.658,.094))
    box(glass,(s*.79,1.598,-.046),(.006,.611,.88))
cyl(canvas,(0,1.881,-1.777),X,.064,1.61)
use('Frame')
# Soft dashboard, shelf, binnacle, needles, switchgear.
pad(vinyl,(0,1.194,.427),(1.544,.225,.181))
pad(black,(0,1.313,.411),(1.586,.036,.222))
box(dark,(.431,1.197,.33),(.612,.13,.015))
pad(vinyl,(.434,1.108,.287),(.66,.051,.127))
pad(black,(-.392,1.297,.343),(.468,.217,.146))
for j,(x,r) in enumerate([(-.48,.081),(-.315,.045),(-.207,.025)]):
    p=V([x,1.311,.262])
    cyl(dark,p,Z,r,.026,48)
    ring(steel,p-.016*Z,Z,r,.004)
    for k in range(41):
        t=(k-20)*.116
        direction=rotate(Y,X,t)
        box(white,p+r*.82*direction-Z*.015,(.0014,r*(.19 if k%5==0 else .083),.002),
            (rotate(X,-Y,t),direction,Z))
    node('Dial%d'%j,p)
    box(orange,p+.304*r*Y-.019*Z,(.003,1.08*r,.003))
    cyl(iron,p-.022*Z,Z,r*.097,.009)
use('Frame')
for j in range(6):
    x=-.134+j*.047
    box(black,(x,1.223,.321),(.034,.059,.041))
    box(orange if j==0 else steel,(x,1.239,.299),(.016,.005,.004))
for j in range(3):
    x=-.597+.134*j
    rod(iron,(x,1.115,.428),(x,.859,.251),.011)
    pad(lug,(x,.856,.248),(.084,.081,.028))
    for k in range(4):box(vinyl,(x,.829+k*.016,.23),(.08,.005,.006))
q=V([-.392,1.213,.085])
normal=unit(Z-.51*Y);vertical=np.cross(normal,X)
cyl(black,q+.132*normal,normal,.039,.26)
rod(black,q+.104*normal,q+.104*normal-.193*X,.009)
node('Helm',q)
# Authored flat at origin; runtime tilts the complete rotating assembly.
ring(vinyl,q,Z,.202,.016,96)
for s in (-1,1):
    rod(black,q+X*s*.204,q-.052*Y-.023*Z,.022)
    for k in range(10):
        t=s*pi/2+(k-4.5)*.106
        cyl(lug,q+rotate(Y,X,t)*.204+Z*.012,Z,.009,.008,12)
cyl(black,q-.022*Z,Z,.063,.068)
pad(vinyl,q-.062*Z,(.165,.082,.023))
# Two mechanically keyed shift levers. Raised H or I diagram on the cap.
for j,(x,z,h) in enumerate([(-.107,.07,.257),(.078,.018,.186)]):
    p=V([x,.966,z])
    use('Frame')
    box(black,p,(.154,.02,.153))
    node('Stick%d'%j,p)
    for i in range(6):ring(lug,p+Y*(.013+i*.012),Y,.061-.007*i,.008,28)
    cyl(steel,p+Y*h*.5,Y,.009,h)
    lathe(black,p,Y,[(h+dy,w) for dy,w in [(-.043,.011),(-.034,.022),(-.022,.032),(0,.037),(.021,.033),(.029,.026),(.03,.001)]])
    ring(steel,p+Y*(h+.028),Y,.026,.0018,30)
    for k in [-1,0,1] if not j else [-1,1]:
        box(white,p+Y*(h+.031)+X*.012*k,(.0016,.001,.024))
    box(white,p+Y*(h+.031),(.025,.001,.0016))
    if not j:box(red,p+Y*(h+.032)-X*.018+Z*.011,(.009,.001,.003))
node('Brake',(.139,.894,-.242))
rod(iron,(.139,.894,-.242),(.139,1.016,-.017),.012)
rod(lug,(.139,.977,-.09),(.139,1.028,.003),.021)
use('Frame')
# Radio: ventilated shell, channel display, mic, coiled lead and whip.
pad(black,(.285,1.027,.335),(.321,.087,.171))
box(iron,(.281,1.027,.242),(.312,.077,.012))
for i in range(16):box(dark,(.239+.007*i,1.028,.234),(.003,.049,.006))
for x in (.158,.209,.405):
    cyl(black,(x,1.028,.224),Z,.019,.031)
    box(white,(x,1.039,.207),(.002,.011,.002))
box(dark,(.363,1.027,.232),(.041,.034,.012))
for x in (.355,.371):
    for y in [1.016,1.038]:box(orange,(x,y,.224),(.012,.002,.002))
    for dx in [-.006,.006]:box(orange,(x+dx,1.027,.224),(.002,.023,.002))
pad(vinyl,(.545,1.081,.186),(.074,.111,.045))
for j in range(7):box(dark,(.545,1.071+.008*j,.162),(.052,.004,.005))
box(black,(.506,1.085,.186),(.01,.052,.033))
pipe(lug,[(.166+t*.38,.997-.171*sin(pi*t)+.009*sin(54*pi*t),.204+.009*cos(54*pi*t)) for t in np.linspace(0,1,300)],.0031,6)
whip=V([.76,1.306,-1.674])
cyl(black,whip,Y,.033,.094)
for i in range(7):ring(steel,whip+Y*(.054+i*.008),Y,.014,.003,20)
for j in range(9):
    q=whip+Y*(.11+j*.171)
    node('Whip%d'%j,q,'Whip%d'%(j-1) if j else 'Frame')
    cyl(black,q+Y*.0855,Y,.0055-.00035*j,.173,10)
cyl(rub,q+Y*.174,Y,.006,.02)
# Binary glTF. Face normals on cut edges; area average within swept profiles.
data=bytearray()
def attr(a):
    xyz=a.ndim==2
    a=a.astype('<f4' if xyz else '<u4')
    index=len(g['accessors'])
    g['accessors'].append(dict(bufferView=index,componentType=5126 if xyz else 5125,
            count=len(a),type='VEC3' if xyz else 'SCALAR',min=np.atleast_1d(a.min(0)).tolist(),max=np.atleast_1d(a.max(0)).tolist()))
    g['bufferViews'].append(dict(buffer=0,byteOffset=len(data),byteLength=a.nbytes))
    data.extend(a.tobytes())
    return index
total=0
for name,groups in mesh.items():
    prim=[]
    g['nodes'][nodes[name]]['mesh']=len(g['meshes'])
    g['meshes'].append(dict(primitives=prim,name=name))
    for material,parts in groups.items():
        vertices=[];indices=[];num=0
        for p,f,_ in parts:
            vertices.append(p);indices.append(f+num);num+=len(p)
        v=np.vstack(vertices)*[1,1,-1]
        f=np.vstack(indices)[:,::-1]
        a,b,c=v[f].transpose(1,0,2)
        area=np.cross(b-a,c-a)
        keep=np.linalg.norm(area,axis=1)>1e-12
        f=f[keep]
        n=np.zeros_like(v)
        for k in range(3):np.add.at(n,f[:,k],area[keep])
        n[np.linalg.norm(n,axis=1)<1e-12]=Y
        n/=np.linalg.norm(n,axis=1)[:,None]
        assert np.isfinite(v).all() and np.isfinite(n).all()
        total+=len(f)
        prim.append(dict(attributes=dict(POSITION=attr(v),NORMAL=attr(n)),indices=attr(f.flatten()),material=material))
g['buffers']=[dict(byteLength=len(data))]
meta=json.dumps(g,separators=(',',':')).encode()
meta+=b' '*(-len(meta)%4)
# Deterministic runtime package. Same segmented archive contract as the truck.
path=Path(__file__).resolve().parents[1]/'patches'/'Aventure90'
path.mkdir(exist_ok=True)
payload=(struct.pack('<4sIII4s',b'glTF',2,28+len(meta)+len(data),len(meta),b'JSON')+meta+struct.pack('<I4s',len(data),b'BIN\0')+data)
archive=io.BytesIO()
with tarfile.open(fileobj=archive,mode='w:xz',preset=6) as out:
    obj=tarfile.TarInfo('Aventure90.glb')
    obj.size=len(payload)
    out.addfile(obj,io.BytesIO(payload))
raw=archive.getvalue()
volumes=[]
chunk=576*1024
for offset in range(0,len(raw),chunk):
    name='90.tar.xz.%02d'%len(volumes)
    (path/name).write_bytes(raw[offset:offset+chunk])
    volumes.append(name)
(path/'archive.json').write_text(json.dumps(dict(volumes=volumes,sha256=hashlib.sha256(raw).hexdigest()),indent=2)+'\n', encoding='utf-8')
print(path,len(nodes),'joints',total,'triangles')
