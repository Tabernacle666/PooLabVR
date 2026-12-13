from core import *
hinge=V((0,628,783))
def build():
    col('10 • Capot basculant')
    hood=joint('TILT_FRONT',hinge,root,'bonnet')
    # Sections transversales. Flancs et ailes passent continûment dans le dessus du capot.
    # y, demi-largeur, sommet de la calandre, sommet aile, rayon de raccord de bord
    stations=[(-413,990,1600,1325,69),(-403,1010,1603,1333,72),(-366,1050,1604,1340,77),(-257,1143,1594,1352,98),(-149,1193,1582,1350,117),(-56,1204,1574,1344,125),(45,1206.5,1563,1337,130),(198,1204,1549,1312,126),(387,1198,1528,1264,112),(527,1187,1511,1223,94),(602,1172,1500,1199,81),(636,1154,1486,1181,68),(661,1122,1461,1160,56),(678,1082,1431,1128,48),(687,1038,1391,1086,41)]
    def sample(y):
        return [np.interp(y,[r[0] for r in stations],[r[i] for r in stations]) for i in range(1,5)]
    def section(y):
        w,z,t,b=sample(y)
        z0=radius-2
        a=606 if heavy else 590
        cut=z0+sqrt(max(0,a*a-y*y))
        low=max(706,cut,720+max(0,-y-320)*1.66)
        mid=548+(y+400)*.05
        path=[(0,z),(141,z-.7),(257,z-3),(405,z-10),(mid-52,z-20),(mid-16,z-29),(mid+6,z-45),(mid+17,z-68),
              (mid+32,t+66),(mid+39,t+37),(mid+51,t+20),(mid+73,t+10),
              ((mid+80+w-b)/2,t+5),(w-b,t),(w-b*.62,t-.05*b),(w-b*.31,t-.2*b),
              (w-b*.105,t-.47*b),(w-.015*b,t-.76*b),(w,t-b),(w-1,(t-b+low)*.5),
              (w-2,low+29),(w+0,low+21),(w+4,low+15),(w+4,low+8),(w,low+2),(w-8,low),(w-34,low+2)]
        return [(-x,y,z) for x,z in reversed(path[1:])]+[(x,y,z) for x,z in path]
    yy=sorted(set([int(q[0]) for q in stations]+list(range(-410,680,5))+[kin for kin in range(525,579)]))
    rows=[section(y) for y in yy];nx=len(rows[0]);ny=len(rows)
    # Hood sheet is an open loft with folded lips, then solidified in Blender
    v=sum(rows,[]);f=[(i,i+1,i+nx+1,i+nx) for j in range(ny-1) for i in range(nx*j,nx*j+nx-1)]
    sh=model('BONNET • crown, wings and rolled arches',v,f,'fleet',hood,True,False)
    mod=sh.modifiers.new('Epaisseur de stratifié','SOLIDIFY');mod.thickness=.004
    mod.offset=-1
    for s,k in [(-1,'L'),(1,'R')]:
        band=[(s*(sample(y)[0]-6),y,section(y)[-2][2]-6) for y in yy if y<540]
        tube('Lip return',band,6,'edge',hood)
        tube('Crown swage',[(s*(443+(y+413)*.064),y,sample(y)[1]-11) for y in yy[:-4]],5,'edge',hood)
        # Narrow hood-side inner returns hide engine, opening remains behind the grille
        poly('Doghouse inner', [(-353,1172),(-360,1515),(567,1417),(643,1142),(560,884),(532,1011),(356,1134),(0,1150)],s*562,s*575,0,'dark',hood,4)
        # Outer apron below the arch turns rearward past the tyre.
        path=[(-595,792),(-575,873),(-530,957),(-465,1046),(-409,1107),(-399,1293),(-368,1244),(-375,1040),(-458,952),(-510,850),(-527,792)]
        side=poly('Rear fender skirt',path,s*989,s*1040,0,'fleet',hood,10)
        box('Splash flap',(s*1055,-556,684),(243,15,258),'rubber',root,6)
        # Fender-mounted hood latches and model plaque
        for y,z in [(-346,1241),(-379,1147)]:
            x=sample(y)[0]
            box('Latch plate',(s*x,y,z),(14,53,42),'zinc',hood,5)
            for a in [-1,1]:bolt('Latch screw',(s*(x+7),y+a*17,z),5,(s,0,0),hood)
        between('Rubber latch',(s*1082,-346,1241),(s*1050,-379,1147),14,'black',hood)
        h=joint('BADGE_'+k,(s*1198,-37,1174),hood,'badge')
        box('Side medallion',(s*1206,-41,1187),(8,239,53),'chrome',h,4)
        box('Side medallion field',(s*1211,-41,1187),(6,232,46),'black',h,2)
        font('Designation','FT-900' if heavy else 'F-700',(s*1215,-41,1187),47,'zinc',h,(pi/2,0,s*pi/2))
        socket('SIDE_MARKER_'+k,(s*1196,307,1114),'side_lamp',hood,(s,0,0))
        # Cast front face pods and fluted turn lenses
        pod=joint('POD_'+k,(s*909,656,966),hood,'module')
        box('Lamp nacelle',(s*895,628,948),(538,141,442),'fleet',pod,66,seg=11)
        box('Lamp nacelle lower return',(s*863,629,763),(525,112,113),'fleet',pod,44,seg=9)
        box('Headlight bezel',(s*884,699,942),(367,32,319),'black',pod,15,seg=10)
        box('Reflector trim',(s*884,716,982),(289,26,191),'chrome',pod,12)
        box('Weather lip',(s*884,730,982),(268,13,171),'black',pod,6)
        box('Sealed beam reflector',(s*884,737,982),(247,12,151),'reflect',pod,5)
        box('Headlamp glass',(s*884,748,982),(246,18,150),'headGlass',pod,9)
        for j in range(-18,19):
            box('Fresnel reed',(s*884+j*6.26,757,982),(3.95,3.4,143-8*(abs(j)==18)),'headGlass',pod,1.6)
        for i in range(4):
            box('Prism',(s*884,759,937+i*30),(232,2,1.55),'headGlass',pod,.72)
        box('Turn housing',(s*884,722,835),(294,26,71),'zinc',pod,9)
        box('Turn lens',(s*884,739,835),(276,18,58),'signal'+k,pod,8)
        for j in range(-19,20):box('Signal prism',(s*884+j*6.8,748,835),(4,3.4,51),'signal'+k,pod,1.6)
        for j in [-1,1]:
            for z in [838,1052]:bolt('Lens screw',(s*884+j*157,718,z),5,Y,pod)
        box('Wraparound marker',(s*1146,640,964),(30,102,98),'marker',pod,14)
        socket('HEADLIGHT_'+k,(s*884,768,982),'low_high',pod,Y)
        socket('TURN_FRONT_'+k,(s*884,752,835),'signal'+k,pod,Y)
        # Two frame ears under each rotating knuckle
        for dx in [-57,57]:
            poly('Hinge bearing',[(456,707),(485,809),(617,789),(674,760),(673,703),(629,679)],s*(405+dx-10),s*(405+dx+10),0,'frame',root,6)
        cyl('Front hinge axle',(s*405,628,783),21,163,'iron',root,X,b=3)
        cyl('Greased hinge',(s*405,628,783),39,88,'iron',hood,X,b=4)
        bolt('Pivot cap',(s*486,628,783),24,(s,0,0),root,thread=True)
        box('Pivot angle',(s*405,652,802),(82,34,139),'iron',hood,6)
        for j in range(2):bolt('Nose fixing',(s*405,634,824+j*36),12,(0,-1,0),hood)
        # Separation between wing and grille
        box('Face return',(s*644,670,1003),(70,90,611),'fleet',hood,31)
    # Painted grille frame, fine expanded mesh, floating bars
    box('Radiator core',(0,525,1094),(1077,96,651),'black',root,19)
    for j in range(-57,58):box('Radiator fin',(j*9,579,1099),(3,10,569),'iron',root,1)
    box('Grille inset',(0,677,1065),(1284,32,697),'dark',hood,15)
    for j in range(-49,50):
        box('Screen',(j*12.5,696,1069),(2.2,7,626),'iron',hood,1)
    for j in range(42):box('Grille screen weave',(0,698,759+j*15),(1204,2.5,2.2),'iron',hood,1)
    for r,yy0,w,h,m in [(22,700,1290,705,'fleet'),(16,718,1252,674,'chrome'),(9,720,1206,631,'black')]:
        tube('Rolled grille perimeter',[(x,yy0,z+1065) for x,z in rr(w,h,61,18)],r,m,hood,0,True,24)
    for j in range(6):
        z=824+95.5*j
        box('Cast horizontal rib',(0,716,z),(1212,47,24),'rim',hood,9)
        box('Polished leading edge',(0,739,z+6),(1198,5,9),'chrome',hood,2)
    for x in [-390,0,390]:
        box('Grille divider',(x,708,1065),(21,26,636),'rim',hood,5)
    ell('Oval surround',(0,747,1110),(257,32,108),'chrome',hood)
    ell('Oval enamel',(0,758,1110),(240,26,95),'ford',hood)
    logo=font('Oval lettering','Ford',(0,772,1110),89,'white',hood,(pi/2,0,pi),.65)
    logo.scale.x=1.10;logo.data.shear=.24
    box('Diesel plaque',(-448,741,875),(226,15,70),'black',hood,6)
    font('Diesel','DIESEL',(-448,750,875),49,'rim',hood,(pi/2,0,pi))
    box('Front valance',(0,662,719),(2144,70,96),'fleet',hood,29)
    # Heavy channel bumper. Pierced front face and rolled flanges.
    b=box('Bumper',(0,752,511),(2330,172.4,253),'rim',root,39,seg=9)
    for s in [-1,1]:
        box('Bumper bolt pad',(s*411,839,512),(141,5,180),'edge',root,2)
        for dx in [-41,41]:
            for dz in [-55,55]:bolt('Bumper bolt',(s*411+dx,842,511+dz),16,Y)
        box('Recovery slot lip',(s*759,839,500),(228,12,75),'iron',root,6)
        box('Recovery slot',(s*759,847,500),(211,6,61),'black',root,3)
        socket('BUMPER_'+('L' if s<0 else 'R'),(s*956,838,507),'fog_or_tow',root,Y)
    box('Plate mount',(0,841,510),(326,8,163),'dark',root,4)
    box('Licence',(0,847,510),(304,4,152),'ivory',root,2)
    font('Plate ID','F • '+variant[1:],(0,850,503),74,'ford',root,(pi/2,0,pi))
    for x in [-106,106]:bolt('Plate fixing',(x,851,569),6,Y)
    stops(hood)
def curve(a,k,N=32):
    A=V((k*605,-65,1001))
    at_rest=V((k*605,102,1245))
    B=hinge+Matrix.Rotation(-a,3,'X')@(at_rest-hinge)
    end=hinge+Matrix.Rotation(-rad(62),3,'X')@(at_rest-hinge)
    pitch=(end-A).length/N
    dy,dz=(B.y-A.y)/pitch,(B.z-A.z)/pitch
    # Catenary of equal, rigid links. Constant horizontal tension, vertical
    # tension increments by one link weight. Solve both end constraints.
    if abs(a-rad(62))<1e-7:return [A.lerp(B,i/N) for i in range(N+1)]
    grid=np.arange(N,dtype=float)-(N-1)/2
    lo=0.;hi=4096.
    for _ in range(36):
        h=(lo+hi)*.5
        vl,vh=-h*8-N,h*8+N
        for _ in range(36):
            v=(vl+vh)*.5
            t=v+grid;norm=np.hypot(h,t)
            if np.sum(t/norm)<dz:vl=v
            else:vh=v
        if np.sum(h/norm)<dy:lo=h
        else:hi=h
    return [A]+[A+V((0,y*pitch,z*pitch)) for y,z in zip(np.cumsum(h/norm),np.cumsum(t/norm))]
def stops(hood):
    col('11 • Retenue de capot')
    for k,side in [(-1,'L'),(1,'R')]:
        arc0=curve(0,k)
        box('Chain frame outrigger',(k*492,-65,992),(158,46,44),'frame',root,6)
        box('Chain backing plate',(k*556,102,1245),(37,76,78),'iron',hood,7)
        for a,par in [(arc0[0],root),(arc0[-1],hood)]:
            box('Chain anchor',a-V((k*23,0,0)),(36,45,38),'iron',par,6)
            ring('Eye',a,19,10,8,'zinc',par,X)
            bolt('Chain fixing',a-V((k*41,0,0)),10,(-k,0,0),par)
        pitch=(arc0[1]-arc0[0]).length
        obj=tube('Link blank',[(x,0,z) for x,z in rr(16,pitch+5.6,7.8,10)],2.8,'zinc',root,0,True,12)
        links=[]
        for i in range(32):
            o=obj if not i else place('link',obj.data,O,root)
            o.name='CHECK_'+side+'_%02d'%i;links.append(o)
        stages[side]=links
