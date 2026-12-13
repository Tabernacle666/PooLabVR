from core import *
back=(0,-1,0)
def gauge(name,x,z,r,units,labels,steps,default=0):
    y=-765
    cyl('Gauge recess',(x,y,z),r+4,19,'black',root,back,96,3)
    ring('Instrument bezel',(x,y-13,z),r+2,r-4,12,'plastic',root,back,120,2)
    ring('Retainer',(x,y-19,z),r-.8,r-2.4,1.35,'nickel',root,back,112,.3)
    cyl('Gauge face',(x,y-10,z),r-2,1.8,'dial',root,back,128)
    big=r>42
    a0=-126 if big else -101
    spread=-2*a0
    # Viewed from -Y, positive Y rotates clockwise.
    for j in range(steps+1):
        th=rad(a0+j*spread/steps)
        major=(j*(len(labels)-1))%steps==0
        length=r*(.13 if major else .066)
        dr=r*.88-length*.5
        m='orange' if name=='RPM' and j/steps>.84 else 'legend'
        box('Index',(x+dr*sin(th),y-11.5,z+dr*cos(th)),(r*(.03 if major else .014),.5,length),m,root,.1,(0,th,0))
    for j,label in enumerate(labels):
        a=rad(a0+j*spread/(len(labels)-1))
        font('Graduation',str(label),(x+r*.62*sin(a),y-12,z+r*.62*cos(a)),r*(.175 if big else .24),'legend',depth=.09,b=.014)
    font('Unité',units,(x,y-12,z-r*.29),r*(.132 if big else .21),'legend',depth=.11,b=.015)
    if name=='SPEED':
        box('Odometer window',(x,y-11.5,z-r*.514),(49,2,12),'black',r=.9)
        for i,num in enumerate('082743'):
            box('Counter reel',(x-20+i*8,y-12.9,z-r*.514),(7.55,.92,10.3),'plastic' if i<5 else 'ivory')
            font('Odo',num,(x-20+i*8,y-13.6,z-r*.514),10,'legend' if i<5 else 'black',depth=.06,b=0)
    if name=='RPM':font('Tach','DIESEL',(x,y-12,z-r*.52),9,'rim',depth=.1,b=.015)
    a=joint('NEEDLE_'+name,(x,y-14,z),root,'gauge')
    pivots[a.name].update(degrees=[a0,a0+spread],labels=labels,default=default)
    poly('Luminous needle',[(x-2,z-r*.21),(x+2,z-r*.21),(x+1,z+r*.85),(x-1,z+r*.85)],y-15.3,y-14.4,1,'pointer',a,.12)
    cyl('Spindle',(x,y-16,z),r*.107,3,'plastic',a,back,36,.6)
    cyl('Glass',(x,y-19.5,z),r-2.3,.44,'gaugeGlass',root,back,112)
def controls():
    col('30 • Poste | instrumentation')
    box('Dashboard shell',(0,-603,1395),(1771,295,419),'dash',root,56,seg=12)
    box('Padded dash top',(0,-623,1607),(1799,337,73),'dash',root,32,seg=10)
    box('Cluster mask',(-475,-745,1473),(719,32,245),'black',root,14)
    box('Instrument binnacle',(-475,-783,1596),(732,98,31),'dash',root,13)
    for x in [-812,-138]:
        for z in [1372,1567]:bolt('Cluster screw',(x,-761,z),4,back)
    gauge('SPEED',-597,1478,87,'km/h',list(range(0,141,20)),70)
    gauge('RPM',-391,1478,87,'RPM  x 100',[0,5,10,15,20,25,30,35],35)
    for n,x,z,labs,u,pos in [
      ('FUEL',-733,1503,['E','½','F'],'FUEL',.68),('TEMP',-733,1410,['C','N','H'],'TEMP',.22),
      ('OIL',-262,1503,[0,40,80],'OIL',.5),('AIR',-262,1410,[0,75,150],'AIR',.71)]:
        gauge(n,x,z,40,u,labs,10,pos)
    for j,(sym,m) in enumerate([('<','pilotL'),('OIL','alarmOil'),('HI','high'),('AIR','alarmAir'),('>','pilotR')]):
        x=-592+50*j
        box('Warning mask',(x,-765,1365),(46,9,18),'black',r=3)
        box('Tell-tale '+sym,(x,-771,1365),(40,6,14),m,root,2)
        font('Icon',sym,(x,-774.5,1365),10,'rim',depth=.075,b=0)
    # Eight spare bus/municipal warning lenses behind individual removable blanks
    for j in range(8):
        x=293+j*55
        port=socket('AUX_LENS_%02d'%j,(x,-761,1334),'dash_lamp_23',root,back)
        key='aux%02d'%j
        mat(key,'8d4917',.1,.23,.32,lit=(key,'ff990a',3.2))
        cyl('Pilot lens',(x,-766,1334),11,8,key,port,back,b=3)
        ring('Panel nut',(x,-763,1334),15,11,7,'iron',port,back,b=1)
        cap=joint('BLANK_%02d'%j,(x,-770,1334),port,'cover')
        cyl('Pilot cap',(x,-773,1334),15,5,'plastic',cap,back,b=2)
    for i,x in enumerate([-810,-721,-203,-110]):
        n=['LIGHTS','WIPER','PARK','AUX'][i]
        w=joint(n,(x,-748,1285))
        font('Knob label',n,(x,-753,1322),13,'legend')
        if i==2:
            box('Brake knob',(x,-808,1285),(48,28,48),'yellow',w,7,(0,pi/4,0))
            font('Air valve','PULL',(x,-823,1285),12,'black',w)
        else:
            cyl('Pull',(x,-796,1285),24,37,'black',w,back,b=6)
            cyl('Trim',(x,-816,1285),13,4,'zinc',w,back,b=1)
        cyl('Spindle',(x,-770,1285),10,61,'zinc',w,back)
    for x in [6,175,778]:
        z=1517
        box('Vent surround',(x,-752,z),(149,36,84),'plastic',r=12)
        box('Plenum',(x,-770,z),(137,8,73),'black',r=3)
        for j in range(6):box('Deflector',(x,-777,z+11*j-27),(123,14,4),'plastic',root,1,(-.4,0,0))
        box('Slider',(x+19,-785,z),(18,9,26),'iron',r=3)
    box('Radio plate',(83,-751,1404),(297,31,100),'black',root,12)
    box('Analog tuner',(85,-769,1415),(182,9,41),'green',r=4)
    font('FM','88   92   96   100   104   108',(83,-774,1419),14,'legend')
    box('Tuner pointer',(36,-776,1414),(2,2,33),'orange')
    for dx in [-117,117]:
        cyl('Knob',(83+dx,-783,1414),20,40,'plastic',axis=back,b=3)
        cyl('Cap',(83+dx,-804,1414),15,4,'nickel',axis=back,b=1)
    for i in range(5):box('Preset',(21+i*31,-781,1378),(27,26,16),'plastic',root,2)
    box('Heater',(88,-751,1282),(296,32,107),'plastic',r=8)
    for j,txt in enumerate(['COOL             WARM','VENT   HEAT    DEF']):
        z=1294-j*41
        box('HVAC slot',(108,-770,z),(206,9,9),'black',r=4)
        font('HVAC label',txt,(107,-770,z+16),12,'legend')
        box('HVAC slider',(46+78*j,-787,z),(19,38,16),'black',r=5)
    cyl('Fan',(-31,-784,1276),20,41,'dark',axis=back,b=4)
    c=joint('GLOVEBOX',(480,-749,1376))
    box('Glovebox lid',(469,-753,1458),(379,29,177),'dash',c,12)
    box('Pull recess',(469,-769,1504),(119,9,39),'black',c,4)
    cyl('Key lock',(469,-776,1504),11,13,'chrome',c,back,b=2)
    box('Ashtray',(381,-757,1244),(184,31,69),'plastic',r=7)
    for j in range(10):box('Defrost grille',(581,-601+j*9,1644),(402,5,3),'black',r=1)
    c=V((-.5*1000,-1098,1548));axis=V((0,-.8717,.49)).normalized()
    between('Column',c-axis*420,c,37,'iron',root,64)
    between('Column shroud',c-axis*247,c-axis*70,48,'plastic',root,64,10)
    wheel=joint('STEERING',c,root,'steer_wheel')
    pivots[wheel.name]['axis']=list(axis)
    up=V((0,axis.z,-axis.y))
    def local(x,y,z=0):return c+V(X)*x+up*y+axis*z
    tube('Steering rim',[local(232*cos(j*tau/160),232*sin(j*tau/160)) for j in range(160)],17,'dash',wheel,0,True,32)
    for i in range(48):
        a=tau*i/48
        ell('Finger scallop',local(225*cos(a),225*sin(a),-8),(24,24,24),'dash',wheel,N=16)
    for s in [-1,1]:
        path=[(s*64,-7,-48),(s*89,-9,-39),(s*167,-35,-11),(s*221,-49,-2)]
        v,f=bridge([[local(x,y+dy,z+dz) for dy,dz in rr(w,21,8,5)] for (x,y,z),w in zip(path,[76,71,49,51])])
        model('Horn spoke',v,f,'plastic',wheel)
    rot=orient(axis)
    cyl('Steering hub',local(0,0,-55),63,73,'black',wheel,axis,b=14)
    box('Horn pad',local(0,0,-18),(223,109,54),'dash',wheel,22,rot,10)
    ell('Oval',local(0,0,10),(92,37,7),'blue',wheel,rot)
    font('Horn emblem','Ford',local(0,0,14),28,'rim',wheel,rot)
    for s in [-1,1]:
        h=joint('RANGE' if s>0 else 'STALK',c-axis*164)
        a=c-axis*156
        b=a+V((s*148,-33,16));d=b+V((s*67,-28,10))
        between('Stalk',a,b,8,'chrome',h)
        between('Handle',b,d,16,'black',h,40,7)
    box('Selector window',(-493,-827,1598),(166,36,34),'plastic',r=8)
    box('Selector inset',(-493,-846,1598),(148,3,27),'black',r=1)
    for j,letter in enumerate('RND321'):
        font('Gear range',letter,(-553+24*j,-848,1601),16,'legend')
    mark=joint('RANGE_INDEX',(-529,-849,1590),root,'gear')
    box('Pointer',rest[mark],(13,3,4),'pointer',mark,1)
    for x,n,ww,hh in [(-557,'BRAKE',145,80),(-342,'THROTTLE',67,157)]:
        pedal=joint(n,(x,-534,1246))
        between('Pedal arm',rest[pedal],(x,-739,1079),12,'iron',pedal)
        rot=(-.34,0,0)
        box('Pedal pad',(x,-748,1070),(ww,28,hh),'rubber',pedal,10,rot)
        for t in range(-int(ww/19),int(ww/19)+1):box('Traction rib',(x+8*t,-763,1076),(4,6,hh-12),'black',pedal,2,rot)
def seat():
    col('31 • Sellerie et garnitures')
    for x in [-612,610]:
        box('Seat pedestal',(x,-1327,1073),(93,419,231),'dark',r=18)
        box('Track',(x,-1327,1189),(109,490,27),'nickel',r=6)
        for y in [-1127,-1527]:bolt('Seat nut',(x,y,963),16,Z)
    # Padded pads, not hard boxes. Rolled piping follows the seams.
    box('Bench cushion',(0,-1336,1217),(1592,526,184),'vinyl',r=88,seg=14)
    box('Bench back',(0,-1540,1496),(1598,178,565),'vinyl',root,83,(.105,0,0),14)
    for j in range(-8,9):
        x=j*82
        box('Vinyl pleat',(x,-1319,1293),(81.7,439,44),'vinylTop',root,21,seg=8)
        box('Back pleat',(x,-1456,1535),(81.7,49,371),'vinylTop',root,23,(.105,0,0),8)
    for x in [-737,737]:
        box('Seat bolster',(x,-1330,1283),(134,431,96),'vinyl',root,46,seg=10)
        box('Back bolster',(x,-1453,1512),(125,92,446),'vinyl',root,43,(.105,0,0),10)
    tube('Piping',[(x,y-1336,1221) for x,y in rr(1597,531,98,14)],4,'seam',root,0,True)
    tube('Back piping',[(x,-1515-z*.105,z+1496) for x,z in rr(1597,560,83,14)],4,'seam',root,0,True)
    for s in [-1,1]:
        box('Retractor',(s*811,-1484,1078),(69,130,161),'belt',r=18)
        box('Buckle',(s*249,-1350,1326),(50,95,88),'black',r=9)
        box('Release',(s*249,-1350,1371),(38,59,8),'red',r=3)
        box('Seat belt strap',(s*813,-1546,1573),(9,51,869),'belt',r=3)
        box('D loop',(s*812,-1549,1989),(32,94,53),'zinc',r=10)
        bolt('Anchor',(s*793,-1549,1989),11,(-s,0,0))
        visor=joint('VISOR_'+('R' if s>0 else 'L'),(s*456,-729,2151))
        box('Sun shade',(s*456,-822,2147),(661,205,30),'vinyl',visor,14)
        cyl('Sun shade rod',(s*462,-729,2151),8,674,'zinc',visor,X)
    box('Dome',(0,-1215,2164),(203,118,26),'ivory',r=13)
    box('Diffuser',(0,-1215,2148),(185,97,19),'white',r=9)
    between('Mirror stem',(0,-626,2168),(0,-798,2066),10,'dark')
    box('Rear view',(0,-805,2066),(278,31,94),'plastic',r=15)
    box('Mirror',(0,-822,2066),(261,6,81),'reflect',r=3)
    socket('DRIVER_EYES',(-500,-1413,1955),'eyes')
    socket('SEAT_L',(-500,-1340,1311),'seat')
    socket('SEAT_R',(500,-1340,1311),'seat')
    socket('BUS_CONSOLE',(-781,-678,1644),'switch_bank')
def build():
    controls();seat()
