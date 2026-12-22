from core import *
def arc(rect,off=0):
    a,b,c,d,r=rect
    return [(x+(a+c)/2,z+(b+d)/2) for x,z in rr(c-a+off*2,d-b+off*2,r+off,12)]
def side(n,path,s,a,b,m,par,r=0):
    return poly(n,path,s*a,s*b,0,m,par,r)
def rake(z):return max(0,z-1595)*.144
def sideframe(n,path,s,a,b,m,par,r=0):
    obj=side(n,path,s,a,b,m,par,r)
    for v in obj.data.vertices:v.co.x-=s*.001*rake(v.co.z*1000)
    return obj
def seal(n,points,s,w,r,m,par):
    return tube(n,[(s*(w-rake(z)),y,z) for y,z in points],r,m,par,0,True)
def dressDoor(s):
    k='R' if s==1 else 'L';sideX=(s,0,0);inn=(-s,0,0)
    y0=-506;yc=-1041
    base=joint('DOOR_BASE_'+k,(s*985,y0,1285),root,'removable')
    D=joint('DOOR_'+k,(s*985,y0,1285),base,'hinge')
    glass=joint('GLASS_'+k,(s*962,-1190,1607),D,'slide')
    for a,z in enumerate([1060,1450]):
        y=y0+36
        box('Fixed pillar keeper',(s*938,y,z),(62,79,125),'edge',root,7)
        box('Removable hinge leaf',(s*974,y,z),(12,70,103),'zinc',base,3)
        cyl('Hinge pin '+k,(s*985,y0,z),8,133,'zinc',base,b=1)
        for t in [-1,0,1]:
            cyl('Hinge barrel',(s*985,y0,z+t*40),13,38,'nickel',D if not t else base,b=1.3)
        for t in [-1,1]:
            removable('DOOR_FIX_%s_%d_%s'%(k,a,'U' if t==1 else 'D'),(s*980,y+10,z+t*30),sideX,base,base.name,8.7,32)
    # Outer pressed door skin, rolled under at the sill, and open cavity for the winding glass
    def panel(n,spec,a,b,m,r):
        return side(n,arc(spec),s,a,b,m,D,r)
    panel('Door skin '+k,(-1596,862,-512,1608,33),984,1001,'fleet',6)
    panel('Inner stamping',(-1594,870,-514,1602,32),899,913,'edge',5)
    for y in [-1579,-530]:box('Door edge',(s*948,y,1233),(84,32,688),'fleet',D,9)
    box('Door drain fold',(s*948,yc,878),(80,1010,30),'fleet',D,7)
    for z,h,dx in [(919,11,4),(1400,17,5),(1414,8,4),(1566,22,5)]:
        box('Body swage',(s*(999+dx*.5),-1054,z),(dx+2,1068,h),'fleet',D,dx*.6)
    for z,m,dx in [(1411,'edge',3),(1610,'black',18)]:
        box('Wiper seal',(s*994,-1054,z),(dx+3,1048,8),m,D,3)
    # Upper frame, quarter light and main rolling glass.
    frame=[(-1597,1580),(-1596,2153),(-1589,2188),(-1569,2205),(-1536,2214),(-778,2214),(-728,2206),(-695,2179),(-511,1627),(-511,1580),(-551,1580),(-551,1621),(-737,2160),(-760,2171),(-1537,2172),(-1555,2162),(-1559,2140),(-1559,1580)]
    sideframe('Stamped window surround',frame,s,919,998,'fleet',D,4)
    main=arc((-1544,1610,-841,2158,22))
    quarter=[(-814,1612),(-566,1612),(-577,1657),(-750,2152),(-814,2152)]
    for w,role,par in [(main,'Sliding safety glass',glass),(quarter,'Vent pane',D)]:
        sideframe(role,w,s,959,964,'window',par,1)
        seal('EPDM weatherstrip',w,s,968,12,'black',D)
        seal('Reveal trim',w,s,981,3.8,'chrome',D)
    sideframe('Division bar',[(-842,1605),(-813,1605),(-813,2173),(-842,2173)],s,927,990,'dark',D,3)
    for x in [919,982]:
        box('Waist felt',(s*x,-1070,1608),(17,1015,19),'black',D,5)
    box('Vent latch',(s*915,-798,1660),(32,60,15),'chrome',D,5)
    # Outer pull, lock and presence switch
    panel('Pull recess',(-1538,1460,-1346,1524,27),1000,1009,'edge',4)
    handle=joint('HANDLE_OUT_'+k,(s*1017,-1441,1510),D)
    box('Lift handle',(s*1020,-1441,1496),(31,161,34),'chrome',handle,10)
    box('Handle lip',(s*1031,-1441,1496),(10,145,19),'dark',handle,4)
    cyl('Key cylinder',(s*1007,-1472,1434),13,15,'chrome',D,sideX,b=2)
    box('Keyway',(s*1015,-1472,1434),(2,3,12),'black',D,1)
    cyl('Lock stem',(s*926,-1503,1621),4,34,'zinc',D)
    cyl('Lock button',(s*926,-1503,1642),8,18,'tan',D,b=3)
    panel('Door card',(-1564,913,-554,1582,28),877,901,'tan',11)
    panel('Vinyl door insert',(-1533,1056,-586,1530,26),866,880,'vinyl',6)
    panel('Inner kick plate',(-1518,945,-603,1050,16),863,878,'pad',6)
    for i in range(37):box('Kick plate flute',(s*862,-1489+i*24,997),(7,8,75),'plastic',D,3)
    for z in [1087,1102,1462,1479,1496]:
        box('Debossed line',(s*865,-1056,z),(5,886,7),'seam',D,2)
    box('Door armrest',(s*812,-1194,1290),(121,399,76),'pad',D,24)
    box('Door armrest pad',(s*805,-1194,1326),(119,405,37),'vinylTop',D,17)
    panel('Latch escutcheon',(-1328,1350,-1074,1439,18),848,870,'pad',5)
    h=joint('HANDLE_IN_'+k,(s*842,-1109,1400),D)
    box('Inner handle',(s*834,-1184,1398),(19,161,29),'zinc',h,7)
    for y,z in [(-1524,1542),(-596,1542),(-1517,939),(-599,939)]:
        bolt('Door card screw',(s*877,y,z),6,inn,D)
    crank=joint('CRANK_'+k,(s*844,-802,1348),D,'crank')
    cyl('Regulator spindle',(s*845,-802,1348),29,46,'pad',D,inn,b=5)
    between('Crank lever',(s*816,-802,1348),(s*807,-739,1285),12,'chrome',crank,32,4)
    cyl('Crank hub',(s*816,-802,1348),20,19,'zinc',crank,inn,b=4)
    cyl('Grip roller',(s*780,-739,1285),19,46,'plastic',crank,inn,b=7)
    bolt('Crank escutcheon',(s*806,-802,1348),6,inn,crank)
    socket('PUDDLE_'+k,(s*970,-1450,860),'door_lamp',D,(0,0,-1))
    socket('DOOR_IO_'+k,(s*960,-536,1204),'harness',D,inn)
    for i in range(2):
        y=-730-i*178
        for z in (1540,2115):
            x=1005-rake(z)
            box('Mirror mounting cleat',(s*x,y,z),(19,44,62),'zinc',D,5)
            for dz in (-20,20):bolt('Mirror screw',(s*(x+10),y,z+dz),6.3,sideX,D)
    # Loop brackets fold around a vertical hinge. Keep glass and backing replaceable.
    m=joint('MIRROR_'+k,(s*1018,-730,1540),D,'swing')
    for z0,z1 in [(1540,1586),(2115,2093)]:
        x=1007-rake(z0)
        tube('Western bow',[(s*x,-730,z0),(s*(x+22),-715,z0),(s*1280,-595,z1),(s*1290,-612,z1),(s*1270,-643,z1),(s*x,-908,z0)],10,'chrome',m,5)
    cyl('Mirror rod',(s*1271,-621,1839),10,534,'chrome',m,b=2)
    box('Mirror casing',(s*1271,-655,1840),(211,60,418),'chrome',m,29,(0,0,s*.16),9)
    box('Mirror edge gasket',(s*1276,-684,1840),(199,12,407),'black',m,6,(0,0,s*.16))
    box('Mirror plate',(s*1277,-691,1840),(187,6,395),'reflect',m,3,(0,0,s*.16))
    for z in [1580,2099]:bolt('Mirror pivot',(s*1271,-621,z),14,Z,m)
    return base,D,glass,crank

def wind():
    # Curved windshield with rolled corners. Two offset skins are joined at their edges.
    def xyz(u,v):
        z=1645+v*535
        x=u*(942-v*82)
        return V((x,-354-215*v-73*u*u-8*(v-.5)**2,z+22*(1-u*u)))
    n=56;h=24
    rows=[]
    for j in range(h+1):
        v=j/h;a=.038*(1-min(1,min(v,1-v)*13))**2
        rows.append([xyz((i*2/n-1)*(1-a),v) for i in range(n+1)])
    verts=sum(rows,[]);edge=rows[0]+[r[-1] for r in rows[1:]]+rows[-1][-2::-1]+[r[0] for r in rows[-2:0:-1]]
    F=[(k,k+1,k+n+2,k+n+1) for j in range(h) for k in range(j*(n+1),j*(n+1)+n)]
    model('Laminated windshield',verts,F,'window',root,True,False)
    for r,y,m in [(21,0,'black'),(5,21,'zinc')]:
        tube('Windshield gasket',[p+V((0,y,0)) for p in edge],r,m,root,0,True,20)
    for s in [-1,1]:
        tube('A pillar',[(s*(970-83*v),-454-210*v,1610+599*v) for v in (0,.5,1)],48,'fleet',N=40)
        tube('A pillar trim',[(s*(944-83*v),-496-214*v,1596+624*v) for v in (0,.5,1)],32,'tan',N=32)
        w=joint('WIPER_'+('L' if s<0 else 'R'),(s*480,-338,1638))
        cyl('Wiper nut',(s*480,-338,1638),17,38,'black',w,Y,b=3)
        tube('Wiper arm',[(s*480,-324,1638),(s*410,-335,1699),(s*74,-356,1730)],9,'dark',w)
        for dz,dy,r,m in [(0,0,8,'black'),(14,5,4,'dark')]:
            tube('Wiper blade',[(s*(50+q),-363-73*((50+q)/942)**2+dy,1718+q*.062+dz) for q in range(0,604,40)],r,m,w)
def shell():
    col('20 • Cabine | structure')
    box('Floor pan',(0,-1097,881),(1825,1336,107),'fleet',r=44,seg=10)
    box('Rubber mat',(0,-1095,942),(1785,1272,30),'black',r=14)
    for i in range(-43,44):box('Floor runner',(i*20,-1039,957),(7,974,5),'rubber',r=2)
    box('Transmission tunnel',(0,-831,976),(512,832,196),'rubber',r=92,seg=12)
    box('Firewall',(0,-431,1250),(1832,119,774),'fleet',r=50,seg=10)
    # Sheet metal rear wall surrounds a genuine opening
    box('Rear cab pressing',(0,-1716,1265),(1876,124,828),'fleet',r=59,seg=10)
    for x in range(-720,721,120):
        box('Rear stiffener',(x,-1777,1253),(48,13,676),'fleet',r=6)
    for s in [-1,1]:
        y=-1692
        path=arc((703,1584,980,2263,62))
        v,f=bridge([[(s*(x-rake(z)),a,z) for x,z in path] for a in (-1775,-1604)])
        body=model('B pillar',v,f,'fleet',root,False);fillet(body.data,38,10)
        box('B pillar foot',(s*924,y,1266),(136,168,827),'fleet',r=53,seg=9)
        box('B pillar trim',(s*768,-1614,1922),(143,58,552),'tan',root,25)
        box('Rocker',(s*925,-1068,827),(151,1252,74),'fleet',r=18)
        box('Threshold',(s*912,-1054,861),(106,1011,12),'zinc',r=4)
        box('A pillar foot',(s*913,-435,1272),(166,138,753),'fleet',r=46,seg=8)
        box('Cowl return',(s*969,-451,1280),(57,102,696),'fleet',r=21)
        for y in [-1475,-647]:
            box('Step outrigger',(s*763,y,575),(682,67,79),'frame',r=8)
            box('Step bracket',(s*762,y,716),(70,69,336),'iron',r=8)
            for z in [629,780]:bolt('Step bolt',(s*799,y,z),12,(s,0,0))
        box('Step tray',(s*989,-1079,606),(381,1016,53),'rim',r=16)
        for j in range(11):
            box('Extruded grip',(s*(834+30*j),-1079,635),(11,957,9),'zinc',r=3)
        for y in [-1468,-692]:
            for x in [885,1127]:bolt('Tread bolts',(s*x,y,634),9,Z)
    box('Backlight header',(0,-1700,2195),(1650,132,131),'fleet',r=42)
    box('Rear glass',(0,-1721,1905),(1454,8,490),'window',r=4)
    for r,y,m in [(23,-1722,'black'),(5,-1746,'zinc')]:
        tube('Rear seal',[(x,y,z+1905) for x,z in rr(1450,479,47,12)],r,m,root,0,True)
    crown=[]
    for z,w,l,r,y in [(2174,1690,1100,90,-1190),(2192,1873,1217,85,-1172),(2217,1927,1252,94,-1171),(2236,1933,1261,108,-1171),(2273,1902,1214,140,-1171),(2301,1810,1138,181,-1178),(2319,1628,979,201,-1181),(2342,1094,641,206,-1188),(2349,662,389,177,-1191)]:
        crown.append([(x,y+dy,z) for x,dy in rr(w,l,r,12)])
    v,f=bridge(crown);model('Pressed compound crown',v,f,'fleet')
    tube('Rain gutter',[(x,y-1171,2221) for x,y in rr(1946,1279,105,14)],9,'edge',root,0,True)
    box('Headlining',(0,-1178,2201),(1722,1112,60),'tan',r=28,seg=10)
    box('Front header',(0,-619,2218),(1742,153,86),'fleet',r=34)
    box('Cowl',(0,-344,1596),(1930,236,118),'fleet',r=56,seg=9)
    for i in range(-44,45):box('Cowl slots',(i*19,-303,1653),(7,68,5),'dark',r=2)
    wind()
    for s in [-1,1]:
        col('21 • Porte '+('gauche' if s<0 else 'droite'));dressDoor(s)
    col('22 • Pavillon | gabarit')
    for i,x in enumerate([-811,-195,0,195,811]):
        z=2295 if abs(x)<700 else 2269
        p=joint('ROOF_LAMP_'+str(i),(x,-707,z),role='module')
        ell('Cast housing',(x,-719,z+7),(106,219,68),'chrome',p)
        ell('Marker gasket',(x,-680,z+17),(96,148,74),'black',p)
        ell('Amber cap',(x,-657,z+23),(89,146,72),'marker',p,N=64)
        for j in range(-4,5):
            ell('Optic prisms',(x+j*8,-613,z+23),(5,65-2*j*j,47-1.4*j*j),'marker',p,N=20)
        for y in [-800,-621]:bolt('Cap screw',(x,y,z+25),5,Z,p)
    for i in range(13):
        x=(i-6)*125
        socket('ROOF_AUX_%02d'%i,(x,-1060,2350-abs(x/750)**2*37),'roof_beacon_M8')
    for s in [-1,1]:
        socket('BUS_CORNER_'+('L' if s<0 else 'R'),(s*766,-594,2237),'warning_lens',root,Y)
