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
iron=paint('Cast','514f4b',.56,.28)
housing=paint('Baked enamel','414444',.37)
turned=paint('Machined','a3a09a',.4,.85)
satin=paint('Trim','37393b',.46)
ruby=paint('Stop cover','e32913',.19,0.,.58)
amber=paint('Signal cover','ff9a1a',.19,0.,.52)
lens=paint('Amber glass','ff9b29',.24,0.,1.,.72)
dark=paint('Void','101113',.94)
rub=paint('Sidewall','302e2d',.79)
lug=paint('Rubber','242321',.84)
wear=paint('Lug face','423c36',.91)
vinyl=paint('Vinyl','373738',.62)
canvas=paint('Duck','af9064',.92)
cord=paint('Binding','d0b68d',.81)
glass=paint('Laminated','90b4bc',.1,.1,.145)
lamp=paint('Fluted','e1e5dc',.14,0.,.23)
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
    # Split the hard end normals, without concentric rings on the caps.
    u,v,k=frame(axis)
    t=np.arange(n)*tau/n
    rim=r*(np.cos(t[:,None])*u+np.sin(t[:,None])*v)
    a,b=V(p)-k*l*.5,V(p)+k*l*.5
    grid(m,[a+rim,b+rim],True)
    fan=[[0,i,i+1] for i in range(1,n-1)]
    add(m,a+rim[::-1],fan)
    add(m,b+rim,fan)
def rod(m,a,b,r,n=12):
    a,b=V(a),V(b)
    cyl(m,(a+b)*.5,b-a,r,np.linalg.norm(a-b),n)
def pipe(m,ps,r,n=10):
    # One continuous sweep, transporting the section through each bend.
    ps=V(ps);u=frame(ps[1]-ps[0])[0]
    t=np.arange(n)*tau/n
    rows=[]
    for j,p in enumerate(ps):
        k=unit(ps[min(j+1,len(ps)-1)]-ps[max(j-1,0)])
        v=unit(np.cross(k,u));u=np.cross(v,k)
        rows.append(p+r*(np.cos(t[:,None])*u+np.sin(t[:,None])*v))
    grid(m,rows,True)
def ring(m,p,axis,r,w,n=48):
    lathe(m,p,axis,[(sin(t)*w,r+cos(t)*w) for t in np.linspace(0,tau,7 if w<.005 else 11)],n)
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
def rim(m,p,w,h,r,path,n=5):
    # Closed rectangular moulding. Cross section in (inset, depth).
    rows=[]
    for inset,z in path:
        row=[]
        for j,(sx,sy) in enumerate([(1,1),(-1,1),(-1,-1),(1,-1)]):
            for t in np.linspace(j*pi/2,(j+1)*pi/2,n):
                row.append(V(p)+X*(sx*(w*.5-r)+(r-inset)*cos(t))+
                           Y*(sy*(h*.5-r)+(r-inset)*sin(t))+Z*z)
        rows.append(row)
    grid(m,rows,True)
def marker(p,axis,m):
    # Sealed base, chrome compression ring, concentric Fresnel lens and screws.
    p=V(p)
    cyl(lug,p,axis,.0395,.016,32)
    ring(turned,p+axis*.009,axis,.035,.0016,32)
    # An aluminised reflector, socket, bulb and optical ribs behind the cover.
    lathe(turned,p,axis,[(.009,.006),(.010,.019),(.014,.027),(.02,.032)],28)
    cyl(iron,p+.011*axis,axis,.007,.009,12)
    cyl(white,p+.018*axis,axis,.005,.008,12)
    for j in range(20):
        ray=rotate(X,Y,tau*j/20)
        rod(m,p+.012*axis+.011*ray,p+.020*axis+.030*ray,.0011,5)
    lathe(m,p,axis,[(.008,.034),(.022,.034),(.028,.031),(.03,.026),(.032,.017),(.033,.0001)],36)
    for r in (.009,.016,.024,.03):
        ring(m,p+(.034-r*.17)*axis,axis,r,.0012,32)
    for side in (-1,1):cyl(turned,p+side*.027*X+.03*axis,axis,.0022,.003,8)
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
            ring(lug,p+w*ax,ax,r,.0016,72)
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
        for l in range(21):
            angle=tau*l/20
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
    # Rotor/drum bolted to the wheel. The knuckle and caliper only steer.
    if i<2:
        lathe(turned,p,a,[(-.092,.09),(-.092,.148),(-.091,.149),(-.079,.149),(-.078,.148),(-.078,.09)],48)
        lathe(housing,p,a,[(-.092,.096),(-.076,.096),(-.071,.073),(-.038,.069),(-.037,.052)],32)
        for side in (-.092,-.078):
            ring(iron,p+a*side,a,.146,.0012,48)
    else:
        lathe(housing,p,a,[(-.116,.055),(-.116,.137),(-.11,.143),(-.044,.143),(-.039,.132),(-.037,.048)],48)
        for x in (-.105,-.095,-.085):ring(iron,p+x*a,a,.143,.0022,40)
    use('Hub%d'%i)
    if i<2:
        c=p-.085*a-.121*Z
        for side in (-1,1):
            pad(iron,c+.023*a*side,(.03,.106,.056),.008)
            for dy in (-.027,.027):
                cyl(housing,c+.036*a*side+dy*Y,a,.024,.014,12)
        for dy in (-.039,.039):
            box(iron,c+dy*Y-.032*Z,(.066,.022,.015))
            fastener(c-.044*a+dy*Y,-a,.006)
        pipe(lug,[c-.042*a,c-.077*a+.042*Y,c-.111*a+.138*Y,c-.156*a+.14*Y],.004,7)
        # Spherical swivel and gaiter, kingpin seats and steering arms.
        swivel=p-.153*a
        lathe(turned,swivel,a,[(.069*sin(t),.069*cos(t)) for t in np.linspace(-1.08,1.08,10)],28)
        ring(lug,swivel-.023*a,a,.064,.005,32)
        lathe(housing,swivel,a,[(-.012,.07),(.002,.074),(.035,.069),(.058,.058),(.065,.05)],24)
        for sign in (-1,1):
            top=swivel+.015*a+sign*.071*Y
            cyl(iron,top,Y,.031,.013,12)
            for z in (-.019,.019):fastener(top+sign*.006*Y+Z*z,sign*Y,.006)
        for arm,drop in ((-.206,.108),(.187,.041)):
            joint=swivel+Z*arm-Y*drop
            rod(housing,swivel-.034*Y,joint,.014)
            cyl(lug,joint,Y,.022,.03,14)
            fastener(joint+.016*Y,Y,.009)
    else:
        cyl(iron,p-.133*a,a,.066,.069)
        cyl(iron,p-.119*a,a,.137,.006,40)
    use('Frame')
    # Moving lengths use local +Z. Only the spring stretches. The
    # polished rod slides inside a rigid barrel attached at the top eye.
    q=p-.26*a
    node('Spring%d'%i,q)
    pipe(iron,[q+.091*rotate(X,Y,t)+Z*(.31*t/(tau*7)) for t in np.linspace(0,tau*7,113)],.009,7)
    node('Piston%d'%i,q)
    cyl(turned,q+.157*Z,Z,.010,.284,16)
    node('Damper%d'%i,q+.410*Y)
    cyl(housing,q+.410*Y-.161*Z,Z,.028,.282,20)
    for t in (.037,.276,.297):ring(iron,q+.410*Y-t*Z,Z,.028,.0027,16)
    cyl(lug,q+.410*Y-.299*Z,Z,.021,.012,16)
    use('Frame')
    top=q+.410*Y
    for sign in (-1,1):
        rod(iron,top+.029*sign*X,q+.106*sign*X+.324*Y,.012)
    cyl(lug,top,X,.022,.058,16)
    fastener(top+.038*a,a,.010)
for i in range(2):
    z=1.18*(-1)**i
    off=.20
    p=V([0,.423,z])
    node('Axle%d'%i,p)
    cyl(housing,p,X,.036,1.234,32)
    q=p+X*off
    out=Z*(-1)**i
    # The front of a Rover banjo is pressed and welded. The ten studs
    # retain the removable third member on the pinion (propeller) side.
    lathe(housing,q,out,[(-.065,.125),(-.055,.152),(-.032,.155),(.022,.151),(.061,.138)],40)
    # Unequal shoulders over the crown wheel, with a flat drain land below.
    u,v,k=X*(-1)**i,Y,out
    def pan(z,r,dx):
        return [q+z*k+dx*X+r*cos(t)*u+max(-.139,r*sin(t))*v for t in np.arange(40)*tau/40]
    grid(housing,[pan(*row) for row in [(.039,.146,0),(.06,.141,0),(.091,.12,.005),(.12,.093,.013),
              (.139,.068,.019),(.147,.046,.022),(.148,.001,.022)]],True)
    ring(iron,q+.049*out,out,.144,.0038,40)
    filler=q+.021*X+.147*out
    cyl(iron,filler,out,.027,.008,20)
    cyl(turned,filler+.006*out,out,.019,.006,12)
    box(dark,filler+.01*out,(.012,.012,.002))
    cyl(iron,q-.15*Y,-Y,.029,.014,16)
    fastener(q-.159*Y,-Y,.014)
    inn=-out
    lathe(iron,q,inn,[(.054,.157),(.068,.157),(.071,.124),(.107,.109),(.148,.079),(.20,.058),(.239,.047)],36)
    for j in range(10):
        d=rotate(X,Y,tau*j/10+.13)
        fastener(q+.07*inn+.14*d,inn,.009)
        if j%2==0:rod(housing,q+.072*inn+.119*d,q+.198*inn+.055*d,.008,7)
    for s in [-1,1]:
        x=s*X
        for dx,r in [(.565,.046),(.576,.057),(.587,.048)]:
            cyl(iron,p+dx*x,X,r,.011,20)
        for j in range(6):fastener(p+.568*x+.045*rotate(Y,Z,tau*j/6),-x,.006)
        b=p+x*.48-Y*.022
        for d in [-1,1]:
            box(iron,b+d*.03*X,(.009,.108,.165))
        seat=p+.516*x
        cyl(housing,seat,Y,.105,.015,22)
        ring(iron,seat+.008*Y,Y,.099,.005,22)
        cyl(lug,seat,X,.021,.073,16)
        cyl(lug,b,X,.036,.069,16)
        fastener(b+.038*x,x,.012)
        root=p+x*.407+Y*.109+inn*.91
        use('Frame')
        box(iron,root+.031*Y,(.061,.094,.076))
        cyl(lug,root,X,.034,.091,18)
        fastener(root+.049*x,x,.013)
        node('Radius%d'%(2*i+int(s>0)),b)
        lathe(housing,b,Z,[(.01,.026),(.14,.029),(.36,.022),(.84,.019),(.91,.027)],14)
        use('Axle%d'%i)
    if not i:
        # Track rod behind, drag link and Panhard rod ahead of the banjo.
        for idx,(arm,drop) in enumerate([(-.206,.108),(.187,.041)]):
            origin=p+arm*Z-drop*Y
            node('Link%d'%idx,origin,'Axle0')
            rod(housing,origin-.623*X,origin+.623*X,.013,14)
            for x in (-.54,.54):cyl(turned,origin+x*X,X,.017,.046,8)
        # Panhard clevises and the steering damper. The rod follows the
        # moving link clamp, sliding through a chassis-side outer sleeve.
        clamp=origin+.17*X
        cyl(iron,clamp,X,.021,.052,16)
        rod(housing,clamp,clamp+.075*Y+.045*Z,.012,10)
        cyl(lug,clamp+.075*Y+.045*Z,Z,.019,.032,14)
        fastener(clamp+.075*Y+.063*Z,Z,.009)

        use('Axle0')
        left=p-X*.486+.171*Z+.17*Y
        right=p+X*.49+.171*Z+.053*Y
        node('Panhard',left)
        cyl(iron,left+.4915*Z,Z,.016,.983,16)
        for key,at,base in [('Frame',left,p-X*.386+.181*Z+.301*Y),('Axle0',right,p+X*.488)]:
            use(key)
            cyl(lug,at,Z,.033,.051,16)
            for step in (-.028,.028):rod(housing,at+step*Z,base+step*Z,.019,10)
            fastener(at+.036*Z,Z,.012)
        mount=p-X*.457+.232*Z+.034*Y
        rod(iron,p-X*.455,mount,.017,12)
        cyl(lug,mount,Z,.025,.039,16)
        fastener(mount+.028*Z,Z,.009)
        node('SteerBody',mount)
        cyl(housing,mount+.186*Z,Z,.023,.337,20)
        for offset in (.031,.345):ring(iron,mount+offset*Z,Z,.023,.002,20)
        node('SteerPin',clamp+.075*Y+.045*Z)
        cyl(turned,p+.17*X+.034*Y+.232*Z-.178*Z,Z,.008,.356,12)
    else:
        crown=p+Y*.13
        cyl(lug,crown,Y,.045,.048,16)
        for s in (-1,1):
            mount=p+X*s*.34+Z*.67+Y*.28
            use('Frame')
            rod(iron,mount,mount+X*s*.04-Y*.096,.022)
            cyl(lug,mount,X,.034,.084,16)
            fastener(mount+.047*s*X,s*X,.012)
            node('Wish%d'%int(s>0),crown)
            cyl(iron,crown+.383*Z,Z,.022,.766,14)
    # Shaft is authored along +Z. Runtime aligns and telescopes it between
    # both joint centres even when the axle articulates.
    start=q+.275*inn
    end=V([.20,.552,.119 if not i else -.251])
    length=np.linalg.norm(end-start)
    node('Shaft%d'%i,start)
    rod(housing,start+.048*Z,start+(length-.05)*Z,.029,18)
    cyl(iron,start+.156*Z,Z,.035,.128,20)
    for a in [.091,.099,.214,.227]:ring(lug,start+a*Z,Z,.034,.003,20)
    for origin,axis in [(start,Z),(start+length*Z,-Z)]:
        cyl(iron,origin-axis*.041,axis,.054,.012,24)
        for j in range(4):fastener(origin-axis*.033+.044*rotate(X,Y,pi*.25+j*pi*.5),axis,.006)
        for arm,d in [(X,axis),(Y,-axis)]:
            cyl(turned,origin,arm,.012,.088,12)
            for sign in (-1,1):
                ear=origin+.032*sign*arm
                cyl(iron,ear,arm,.019,.014,14)
                rod(iron,ear,origin+.038*d+.017*sign*arm,.012,9)
use('Frame')
for s in [-1,1]:
    rail=[(-1.815,.695),(-1.42,.77),(-.927,.77),(-.65,.59),(.69,.59),(.992,.767),(1.50,.767),(1.803,.617)]
    for (z,y),(zz,yy) in zip(rail,rail[1:]):
        d=unit(V([0,yy-y,zz-z]))
        box(iron,(s*.378,(y+yy)/2,(z+zz)/2),(.09,.144,sqrt((y-yy)**2+(zz-z)**2)+.012),(X,np.cross(d,X),d))
    for z in (-1.18,1.18):
        box(housing,(s*.463,.757,z),(.245,.069,.212))
        cyl(housing,(s*.516,.736,z),Y,.105,.019,28)
        for dz in (-.079,.079):fastener((s*.584,.733,z+dz),-Y,.008)
    box(iron,(s*.62,.625,-.063),(.37,.189,1.049))
for z in (-1.805,-.79,.105,.65,1.69):
    box(iron,(0,.683 if z in (-.79,.65) else .619,z),(.91,.092,.071))
# Transfer case, ribbed alloy gearbox, engine and indirect plumbing.
cyl(iron,(.04,.62,.22),Z,.154,.72)
for j in range(11):ring(steel,(.04,.62,.09+.044*j),Z,.151,.005)
pad(iron,(.09,.61,-.052),(.37,.34,.26))
# Twin chassis outriggers, elastomer mounts and the turbo diesel on its own axis.
for side in (-1,1):
    pad(iron,(side*.303,.784,1.106),(.168,.047,.138),.006)
    cyl(lug,(side*.265,.829,1.106),Y,.048,.056,16)
    fastener((side*.265,.869,1.106),Y,.012)
    box(turned,(side*.225,.856,1.106),(.117,.018,.094))
cyl(iron,(.20,.552,-.203),Z,.119,.092,28)
cyl(iron,(.20,.552,.073),Z,.057,.079,24)
node('Diesel',(0,.832,1.09))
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
for z in (.811,1.367):
    for dx in (-.09,.09):fastener((dx,1.26,z),Y)
pipe(lug,[(.032,1.083,1.44),(.06,1.226,1.469),(.25,1.225,1.523),(.271,1.205,1.558)],.026)
# Fan belt, timing cover and pressed oil pan.
pad(housing,(0,.646,1.141),(.34,.177,.553),.033)
box(iron,(0,.726,1.14),(.372,.017,.58))
for x in (-.172,.172):
    for z in np.linspace(.902,1.382,6):fastener((x,.716,z),-Y,.006)
pipe(lug,[(-.11,.884,1.508),(.079,.824,1.508),(.221,1.088,1.508),(.184,1.132,1.508),(-.15,1.179,1.508),(-.19,1.116,1.508),(-.11,.884,1.508)],.009)
use('Frame')
pad(black,(0,.994,1.583),(.929,.597,.081))
for j in range(39):box(iron,(-.446+j*.023,1.,1.628),(.006,.516,.006))
box(housing,(0,1.276,1.588),(.998,.032,.106))
for x in (-.407,-.254,.251,.403):fastener((x,1.296,1.581),Y,.009)
pad(white,(.395,1.218,.77),(.181,.126,.19),.027)
cyl(black,(.394,1.289,.77),Y,.032,.02,22)
cyl(housing,(-.34,1.134,.693),Z,.129,.123,32)
cyl(turned,(-.34,1.144,.826),Z,.038,.161,20)
pad(white,(-.34,1.203,.833),(.08,.069,.129),.012)
cyl(black,(-.34,1.247,.833),Y,.023,.021)
use('Diesel')
for x,y,r in [(0,.9,.113),(.172,1.075,.056),(-.136,1.116,.06)]:
    cyl(iron,(x,y,1.482),Z,r,.051)
    ring(lug,(x,y,1.501),Z,r,.009)
use('Frame')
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
    pad(cream,(s*.674,1.016,1.776),(.29,.539,.042),.018)
    box(cream,(s*.648,1.102,-1.16),(.328,.026,1.21))
    for w in (.544,.599,.654,.709,.764):box(edge,(s*w,1.116,-1.16),(.01,.005,1.191))
    box(cream,(s*.491,.958,-1.16),(.019,.309,1.21))
    box(steel,(s*.805,1.267,-1.156),(.047,.026,1.306))
    box(edge,(s*.812,1.235,-1.156),(.018,.012,1.299))
    # Return on the rear side and the two end caps of the inner wheel box.
    for z in (-1.762,-.56):box(cream,(s*.656,.957,z),(.298,.31,.01))
    for z in (-1.614,-.731):
        box(steel,(s*.804,1.277,z),(.04,.006,.07))
        cyl(dark,(s*.804,1.281,z),Y,.013,.002,16)
    for z in (-1.694,-1.37,-1.022,-.664):
        box(steel,(s*.825,1.184,z),(.009,.031,.027))
        fastener((s*.83,1.195,z),s*X,.003)
    if s==1:
        neck=V([.825,1.04,-.624])
        pad(lug,neck,(.014,.173,.135),.009)
        cyl(iron,neck+.011*X,X,.056,.019,28)
        ring(turned,neck+.022*X,X,.045,.004,28)
        cyl(black,neck+.025*X,X,.042,.015,28)
        box(satin,neck+.037*X,(.013,.021,.072))
        cyl(turned,neck+.045*X,X,.008,.004,12)
        box(dark,neck+.048*X,(.003,.003,.011))
    box(edge,(s*.819,1.255,1.157),(.006,.005,1.199))
    box(lug,(s*.822,1.236,1.38),(.01,.042,.075))
    pad(amber,(s*.831,1.236,1.38),(.013,.032,.067),.005)
    for z in np.linspace(-1.76,-.559,17):fastener((s*.825,1.238,z),s*X,.0037)
    for z in (-1.694,-1.37,-1.022,-.664):
        rod(iron,(s*.835,1.172,z),(s*.851,1.201,z),.005)
    # Shallow headlamp surround with a radiused return, small corner screws,
    # and the two outboard marker lamps sharing the same black backplate.
    plate=V([s*.67,1.054,1.807])
    pad(satin,plate,(.293,.305,.021),.009)
    rim(black,plate,.301,.313,.023,[(0,-.008),(0,.009),(.004,.014),(.01,.014),(.013,.01)])
    for dx in (-.124,.124):
        for dy in (-.129,.129):fastener(plate+dx*X+dy*Y+.012*Z,Z,.0034)
    p=V([s*.637,1.061,1.814])
    cyl(dark,p+.007*Z,Z,.105,.013,48)
    lathe(black,p,Z,[(.005,.108),(.01,.107),(.024,.099),(.027,.091),(.021,.088)],56)
    ring(nickel,p+.025*Z,Z,.09,.0028,56)
    lathe(turned,p,Z,[(.014,.003),(.016,.037),(.022,.073),(.026,.087)],48)
    cyl(iron,p+.019*Z,Z,.013,.011,16)
    cyl(white,p+.029*Z,Z,.008,.011,18)
    # Crown and fine fluting follow the lens instead of floating in front.
    def depth(x,y):return .048-.022*(x*x+y*y)/.088**2
    lathe(lamp,p,Z,[(depth(r,0),r) for r in np.linspace(.088,.0001,11)],56)
    for j in range(-12,13):
        x=j*.0069;half=sqrt(.087**2-x*x)
        grid(turned,[[p+X*xx+y*Y+Z*(depth(xx,y)+dz) for xx,dz in
                      [(x-.0006,.00028),(x,.001),(x+.0006,.00028)]] for y in np.linspace(-half,half,11)])
    for r in (.036,.058,.08):
        ring(turned,p+Z*(depth(r,0)+.0002),Z,r,.00062,56)
    for r in (.026,.083):ring(lamp,p+depth(r,0)*Z+Z*.0004,Z,r,.001,44)
    for h,m in [(1.164,lamp),(1.003,amber)]:marker([s*.77,h,1.824],Z,m)
    pad(cream,(s*.674,.711,1.775),(.289,.091,.043),.009)
    box(cream,(s*.697,.91,-1.791),(.25,.699,.035))
    for h,m in [(1.192,amber),(1.063,ruby)]:marker([s*.74,h,-1.817],-Z,m)
    pad(lug,(s*.726,.835,-1.817),(.138,.083,.021),.009)
    pad(turned,(s*.726,.835,-1.831),(.118,.065,.005),.002)
    pad(lamp if s>0 else ruby,(s*.726,.835,-1.837),(.128,.075,.026),.008)
    for dx in np.linspace(-.055,.055,12):
        box(lamp if s>0 else ruby,(s*.726+dx,.835,-1.851),(.002,.061,.002))
    for dx in (-.055,.055):fastener((s*.726+dx,.835,-1.852),-Z,.003)
    for z in (-1.75,.612):
        box(lug,(s*.711,.412,z),(.326,.385,.016))
    box(black,(s*.77,.571,-.014),(.077,.077,1.079))
    box(edge,(s*.825,.683,0),(.003,.004,.983))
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
pad(cream,(0,1.024,-1.792),(1.156,.465,.044),.007)
for y in (.883,1.182):
    pad(edge,(0,y,-1.816),(.838,.008,.007),.003)
    pad(cream,(0,y+.004,-1.818),(.823,.007,.006),.002)
for x in (-.572,.572):
    box(lug,(x,1.024,-1.812),(.006,.415,.009))
    for y in (.907,1.017,1.13):fastener((x*.962,y,-1.816),-Z,.0038)
for y in (.833,1.242):box(steel,(0,y,-1.823),(1.215,.043,.027))
for s in (-1,1):
    box(cream,(s*.473,1.018,-1.82),(.062,.38,.025))
    cyl(iron,(s*.473,.835,-1.852),X,.018,.141)
    fastener((s*.47,.89,-1.843),-Z,.012)
    # Galvanised over-centre tailgate catches, pin, and a pressed stiffener.
    box(steel,(s*.562,1.164,-1.843),(.113,.038,.012))
    box(iron,(s*.535,1.165,-1.854),(.023,.065,.013))
    cyl(turned,(s*.543,1.165,-1.867),Y,.009,.074,12)
    rod(steel,(s*.549,1.165,-1.87),(s*.626,1.182,-1.862),.007)
    for dx in (.522,.611):fastener((s*dx,1.159,-1.852),-Z,.005)
    box(edge,(s*.474,1.022,-1.838),(.034,.294,.012))
    for dh in (.908,1.125):fastener((s*.473,dh,-1.848),-Z,.006)
    box(black,(s*.569,.638,-1.84),(.441,.121,.07))
    for x in (.418,.484,.715):fastener((s*x,.652,-1.885),-Z,.011)
# Folded channel bumper with open returns, end caps and recessed bolt heads.
pad(housing,(0,.641,1.852),(1.786,.119,.014),.005)
for y in (.583,.699):box(housing,(0,y,1.812),(1.78,.008,.092))
for s in (-1,1):
    pad(lug,(s*.881,.641,1.816),(.034,.122,.104),.009)
    for x in (.354,.419):
        cyl(black,(s*x,.643,1.859),Z,.018,.003,16)
        fastener((s*x,.643,1.863),Z,.009)
    ring(iron,(s*.392,.548,1.829),X,.041,.009)
    box(housing,(s*.392,.574,1.826),(.063,.034,.055))
# The panel behind the grille carries the radiator. Paint shows on the
# upper lip and the skirt below, with daylight between horizontal louvres.
box(cream,(0,.786,1.741),(1.079,.167,.057))
box(edge,(0,.843,1.773),(1.047,.008,.008))
box(cream,(0,1.241,1.73),(1.062,.071,.062))
box(dark,(0,1.042,1.666),(1.059,.409,.023))
for x in np.linspace(-.495,.495,72):box(housing,(x,1.041,1.684),(.003,.362,.013))
for y in np.linspace(.88,1.205,21):box(iron,(0,y,1.689),(1.002,.002,.009))
for x in (-.518,.518):box(edge,(x,1.04,1.735),(.031,.4,.121))
g0=V([0,1.045,1.783])
rim(black,g0,1.059,.399,.027,[(0,-.045),(0,.011),(.004,.018),(.014,.018),(.018,.013),(.018,-.049)])
for x in np.linspace(-.484,.484,9):box(satin,(x,1.045,1.751),(.006,.37,.049))
for y in np.linspace(.869,1.221,8):
    # Swept louvre section: leading edge rolled down and mitred into jambs.
    grid(satin,[[V([x,y+dy,1.796+dz-.012*(abs(x)>.503)]) for dy,dz in
            [(-.003,-.069),(-.009,-.003),(-.006,.004),(.003,.004),(.006,-.001),(.01,-.069)]]
            for x in (-.516,-.499,.499,.516)])
for s in (-1,1):
    for y in (.914,1.067,1.171):
        cyl(black,(s*.495,y,1.781),Z,.012,.039,14)
        fastener((s*.495,y,1.803),Z,.005)
    for y in (.863,1.229):fastener((s*.171,y,1.804),Z,.005)
node('Bonnet',(0,1.325,.549))
pad(cream,(0,1.307,1.155),(1.055,.075,1.181),.027)
box(lug,(0,1.272,1.732),(1.002,.009,.029))
pad(cream,(0,1.348,1.125),(.894,.036,1.09),.017)
for s in (-1,1):
    box(iron,(s*.383,1.361,.624),(.064,.022,.145))
    cyl(steel,(s*.383,1.368,.56),X,.021,.098)
    cyl(lug,(s*.489,1.389,1.045),Y,.018,.079)
    for x in (.267,.312):
        cyl(iron,(s*x,1.371,.722),Y,.009,.011)
    use('Frame')
    pad(black,(s*.665,1.315,.863),(.162,.019,.256))
    for j in range(12):
        box(iron,(s*.665,1.325,.759+j*.019),(.138,.007,.006))
    use('Bonnet')
use('Frame')
# Footwell, two-part doors, exposed hinges.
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
    for z in (-.479,.486):
        box(lug,(s*.815,.961,z),(.011,.575,.009))
    pad(black,(s*.807,1.261,.003),(.062,.043,1.008))
    pad(lug,(s*.832,1.131,-.374),(.014,.071,.155),.006)
    pad(dark,(s*.84,1.131,-.374),(.005,.052,.117),.002)
    cyl(turned,(s*.842,1.079,-.417),s*X,.011,.012,18)
    for dz in (-.053,.053):
        box(satin,(s*.844,1.136,-.374+dz),(.02,.019,.018))
    rod(iron,(s*.848,1.136,-.425),(s*.848,1.136,-.318),.012)
    # Pull loop and the inner latch behind it.
    pipe(satin,[(s*.746,1.028,.218),(s*.703,1.081,.14),(s*.703,1.081,-.073),(s*.746,1.028,-.129)],.012)
    box(black,(s*.748,1.172,-.32),(.015,.051,.106))
    rod(turned,(s*.74,1.174,-.355),(s*.722,1.177,-.28),.007)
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
# Instrument silk screen. Strokes use a 4 x 6 grid and share the instrument
# primitive. No font files, HUD or per-character draw calls.
glyphs={
'0':'0116364541301001','1':'142620 1040','2':'0516364543030040','3':'063645443323 33424000',
'4':'4640 360242','5':'4606033342413000','6':'46360501103041423303','7':'064610',
'8':'1304051636454433130201103041423313','9':'0030414536160504133344',
'A':'000416364440 0343','B':'00063645443303 3342413000','C':'46361605011040',
'D':'00062645412000','E':'46060040 0333','F':'000646 0333','G':'46361605011030414323',
'H':'0006 0343 4640','I':'0646 2620 0040','K':'0006 460240','L':'060040','M':'0006234640',
'N':'00064046','O':'0116364541301001','P':'00063645443303','Q':'0116364541301001 2240',
'R':'00063645443303 2340','S':'46160504133342413000','T':'0646 2620','U':'060110304146',
'V':'062046','W':'0600234046','X':'0640 0046','/':'0046','-':'0343',' ':'',
}

def legend(m,p,string,h,vertical=Y):
    step=h*.99
    for i,ch in enumerate(string):
        center=V(p)+step*(i-(len(string)-1)*.5)*X
        for path in glyphs[ch].split():
            points=[center+h/6*((int(x)-2)*X+(int(y)-3)*vertical) for x,y in zip(path[::2],path[1::2])]
            for start,end in zip(points,points[1:]):
                d=unit(end-start)*(.068*h)
                perp=np.cross(np.cross(X,vertical),d)
                a=start-.72*d;b=end+.72*d
                quad(m,a-perp,a+perp,b+perp,b-perp)
# Recessed binnacle, return around the sun visor, screws and warning strip.
pad(black,(-.392,1.224,.374),(.394,.19,.098),.014)
node('Cluster',(-.392,1.289,.278))
pad(vinyl,(-.392,1.289,.309),(.429,.196,.064),.018)
panel=V([-.392,1.289,.278])
box(satin,panel,(.403,.17,.012))
rim(black,panel,.424,.19,.019,[(0,.014),(0,-.017),(.004,-.023),(.011,-.023),(.014,-.007)])
pad(vinyl,(-.392,1.382,.292),(.435,.023,.108),.009)
for x in (-.582,-.202):
    for y in (1.224,1.354):fastener((x,y,.268),-Z,.0035)
for j,(x,y,r) in enumerate([(-.297,1.281,.058),(-.392,1.307,.030),(-.457,1.307,.030),(-.522,1.307,.030)]):
    use('Cluster')
    p=V([x,y,.267])
    cyl(dark,p,Z,r,.012,48)
    lathe(black,p,-Z,[(0,r+.004),(.01,r+.004),(.013,r),(.012,r-.002),(.006,r-.004)],44)
    ring(turned,p-.012*Z,Z,r,.001,44)
    face=p-.0066*Z
    if j<=1:
        steps=32 if j==0 else 20
        for k in range(steps+1):
            t=-2.3+4.6*k/steps
            d=rotate(Y,X,t);major=k%4==0
            mark=red if j==1 and k>16 else white
            box(mark,face+r*.82*d,(.0012,r*(.16 if major else .072),.0005),(rotate(X,-Y,t),d,Z))
            if major:
                legend(white,face+d*r*.57,str(k*5 if j==0 else k//4),.0074 if j==0 else .0057)
        legend(white,face-Y*r*.39,'KM/H' if j==0 else 'RPM',.0051 if j==0 else .0042)
        if j==1:legend(white,face+Y*.009,'X1000',.0031)
    else:
        for k in range(9):
            t=(k-4)*.245
            box(red if k==8 else white,face+r*.8*rotate(Y,X,t),(.0014,.005 if k%4==0 else .0026,.0005),
                (rotate(X,-Y,t),rotate(Y,X,t),Z))
        legend(white,face-Y*.012,'LOAD' if j==2 else 'V',.0055)
        for direction,ch in [(-1,'0' if j==2 else '10'),(1,'1' if j==2 else '16')]:
            legend(white,face+X*direction*.016+Y*.008,ch,.005)
    node('Dial%d'%j,p,'Cluster')
    box(orange,p+.311*r*Y-.009*Z,(.0021,1.06*r,.001))
    cyl(housing,p-.011*Z,Z,r*.1,.005,16)
use('Cluster')
pad(black,(-.495,1.241,.268),(.162,.049,.01),.004)
for j,ch in enumerate(('P','L','D','R')):
    x=-.552+j*.038
    box(dark,(x,1.241,.261),(.033,.031,.005))
    legend(satin,(x,1.241,.257),ch,.016)
    node('Tell%d'%j,(x,1.241,.256),'Cluster')
    legend(lens if j else red,(x,1.241,.256),ch,.016)
    use('Cluster')
use('Frame')
for j in range(6):
    x=-.134+j*.047
    pad(housing,(x,1.223,.321),(.038,.065,.041),.006)
    pad(black,(x,1.223,.301),(.032,.054,.013),.004)
    box(orange if j==0 else steel,(x,1.239,.294),(.016,.004,.002))
    for h in range(3):box(satin,(x,1.202+h*.005,.293),(.025,.002,.002))
for x in (.275,.575):
    box(lug,(x,1.238,.32),(.224,.093,.024))
    for k in range(6):box(satin,(x,1.207+.012*k,.304),(.209,.004,.013))
    box(black,(x,1.241,.294),(.017,.029,.009))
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
rim(black,q-.074*Z,.139,.066,.016,[(0,.002),(0,-.001),(.002,-.001),(.003,.002)])
for side in (-1,1):
    for i in range(4):box(satin,q-.075*Z+X*side*(.042+.005*i),(.002,.028,.002))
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
    cap=p+Y*(h+.031)
    for xslot in ([-.006,.006,.018] if not j else [-.009,.009]):
        box(white,cap+X*xslot,(.001,.0005,.015))
    box(white,cap,(.037 if not j else .018,.0005,.001))
    if not j:
        box(white,cap+X*(-.018)+Z*.0035,(.001,.0005,.007))
        for k,ch in enumerate('R135'):legend(red if not k else white,cap+X*(k-1.5)*.012+Z*.012,ch,.0054,Z)
        for k,ch in enumerate('24'):legend(white,cap+X*(k-.5)*.012-Z*.012,ch,.0054,Z)
    else:
        for a in [-1,1]:legend(white,cap+.012*a*Z,'L' if a>0 else 'H',.006,Z)
node('Brake',(.139,.894,-.242))
rod(iron,(.139,.894,-.242),(.139,1.016,-.017),.012)
rod(lug,(.139,.977,-.09),(.139,1.028,.003),.019)
release=unit(V([0,.051,.093]))
cyl(turned,V([.139,1.028,.003])+release*.007,release,.009,.016,16)
for t in range(9):
    ring(satin,V([.139,.977,-.09])+release*(.01*t+.01),release,.0188,.0013,18)
use('Frame')
# Radio: ventilated shell, channel display, mic, coiled lead and whip.
# Under-dash CB. Tilt the entire face up to the seated eye.
cb=V([.28,1.03,.227])
pad(housing,(.28,1.03,.326),(.327,.09,.179),.01)
for x in (.124,.436):
    box(iron,(x,1.067,.322),(.009,.117,.077))
    fastener((x,1.042,.327),X if x>.3 else -X,.008)
for k in range(23):box(dark,(.167+.01*k,1.076,.306),(.004,.002,.084))
node('Radio',cb)
pad(black,cb,(.321,.094,.026),.008)
rim(turned,cb,.32,.092,.008,[(0,0),(0,-.012),(.002,-.016),(.003,-.016),(.004,-.013)])
for side in (-1,1):
    for h in (-.034,.034):fastener(cb+side*.147*X+h*Y-.014*Z,-Z,.0024)
for x,label,r,turn in [(-.115,'VOL',.017,.36),(-.066,'SQ',.017,-.82),(.112,'CH',.024,.93)]:
    p=cb+x*X-.006*Y
    cyl(turned,p-.016*Z,Z,r+.002,.006,28)
    cyl(black,p-.028*Z,Z,r,.027,32)
    cyl(satin,p-.042*Z,Z,r*.83,.003,32)
    for i in range(20):
        a=tau*i/20;d=rotate(Y,X,a)
        box(housing,p+d*r-.031*Z,(.002,.002,.018),(rotate(X,-Y,a),d,Z))
    for i in range(9):
        a=(i-4)*.58;d=rotate(Y,X,a)
        box(white,p+(r+.005)*d-.014*Z,(.001,.003,.001),(rotate(X,-Y,a),d,Z))
    box(white,p+rotate(Y,X,turn)*r*.61-.044*Z,(.0017,r*.65,.0008),(rotate(X,-Y,turn),rotate(Y,X,turn),Z))
    legend(white,cb+x*X+.03*Y-.014*Z,label,.0086)
box(dark,cb+.046*X-.016*Z,(.063,.046,.007))
legend(lens,cb+.046*X-.020*Z,'19',.028)
legend(white,cb+.046*X+.032*Y-.014*Z,'CB 40',.006)
box(white,cb-.018*X+.009*Y-.014*Z,(.056,.025,.002))
for i in range(11):
    box(red if i>7 else dark,cb+(-.04+.0044*i)*X+.015*Y-.016*Z,(.001,.007 if i%2==0 else .004,.001))
rod(red,cb-.02*X-.003*Y-.017*Z,cb-.035*X+.014*Y-.017*Z,.0008,6)
for i in range(2):
    x=-.032+i*.029
    box(dark,cb+x*X-.02*Y-.015*Z,(.021,.012,.004))
    box(turned,cb+(x-.005)*X-.02*Y-.021*Z,(.008,.01,.009))
    legend(white,cb+x*X-.035*Y-.014*Z,'AM' if i==0 else 'FM',.005)
cyl(turned,(.166,.995,.207),Z,.01,.024,16)
use('Frame')
# Steel clip, chassis jack and a flexible strain relief at either end.
dock=V([.211,1.166,.198])
box(housing,dock+.081*Z,(.027,.018,.112))
pad(iron,dock+.031*Z,(.052,.082,.008),.006)
for side in [-1,1]:
    fastener(dock+.032*side*Y+.026*Z,-Z,.003)
    box(turned,dock+.024*side*X+.021*Z,(.005,.034,.019))
node('Handset',dock)
pad(vinyl,dock,(.073,.117,.045),.014)
pad(lug,dock+.002*Z,(.074,.115,.007),.003)
pad(black,dock+.019*Y-.022*Z,(.062,.059,.006),.003)
for j in range(-3,4):
    box(satin,dock+(.018+.007*j)*Y-.025*Z,(.053-.002*j*j,.003,.003))
for j in range(3):
    box(satin,dock-(.032+j*.006)*Y-.022*Z,(.038-.005*j,.002,.003))
cyl(black,dock-.068*Y,Y,.008,.024,14)
for j in range(4):ring(lug,dock-(.062+.005*j)*Y,Y,.008,.0016,12)
button=dock-.039*X+.006*Y
node('Press',button,'Handset')
pad(black,button,(.012,.052,.032),.005)
for j in range(-3,4):box(vinyl,button-.006*X+j*.005*Y,(.002,.002,.025))
# Each turn starts and ends on the local Z axis, even under axial stretch.
for j in range(22):
    socket=V([.166,1.009,.185])
    node('Coil%d'%j,socket)
    pipe(lug,[socket+V([.008*(cos(tau*t)-1),.008*sin(tau*t),.04*t])
              for t in np.linspace(0,1,15)],.00265,6)
use('Frame')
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
            count=len(a),type=('VEC3' if a.shape[1]==3 else 'VEC2') if xyz else 'SCALAR',min=np.atleast_1d(a.min(0)).tolist(),max=np.atleast_1d(a.max(0)).tolist()))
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
        attributes=dict(POSITION=attr(v),NORMAL=attr(n))
        if material in (cream,edge):
            # Rest-space coordinates in metres. Dirt stays on moving panels.
            rest=v*[1,1,-1]+piv[name]
            attributes['TEXCOORD_0']=attr(rest[:,[0,2]])
            attributes['TEXCOORD_1']=attr(rest[:,[1,0]])
        prim.append(dict(attributes=attributes,indices=attr(f.flatten()),material=material))
# Never ship an unclassified finish: the importer otherwise drops its
# optical identity while still loading a seemingly valid GLB.
root=Path(__file__).resolve().parents[1]
materials=root/'assets'/'materials'
bindings=json.loads((materials/'bindings.json').read_text(encoding='utf-8'))['sources']['Aventure90.glb']['slots']
library=json.loads((materials/'library.json').read_text(encoding='utf-8'))['materials']
assert set(bindings)=={m['name'] for m in g['materials']}
assert set(bindings.values())<=set(library)
g['buffers']=[dict(byteLength=len(data))]
meta=json.dumps(g,separators=(',',':')).encode()
meta+=b' '*(-len(meta)%4)
# Deterministic runtime package. Same segmented archive contract as the truck.
path=root/'patches'/'Aventure90'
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
