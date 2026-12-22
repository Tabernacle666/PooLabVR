from core import *
z0=radius
def rail(s,stations):
    # Rolled channel section with two root fillets and drilled web.
    path=[(0,0),(0,-266),(-79,-266),(-79,-256),(-21,-256),(-16,-255),(-12,-251),(-10,-245),(-10,-21),(-12,-15),(-16,-11),(-21,-10),(-79,-10),(-79,0)]
    ob=poly('RH rail' if s>0 else 'LH rail',[(s*(432+x),1026+z) for x,z in path],rear,616,1,'frame',root,2.1)
    # Web punched by four rows of evenly registered fastener dies
    holes=[]
    for y in stations:
        for dz in [-74,74]:
            for dy in [-42,42]:holes.append((y+dy,894+dz,9.5))
    for i in range(1,int((-rear-1800)/152.4)):
        y=rear+i*152.4
        if min(abs(y-st) for st in stations)>103:
            for z in (834,952):holes.append((y,z,9))
    if not draft:
        V1=[];F=[]
        for y,z,r in holes:
            v,f=bridge([[(x,y+r*cos(j*tau/24),z+r*sin(j*tau/24)) for j in range(24)] for x in (s*407,s*451)])
            F.extend(tuple(i+len(V1) for i in face) for face in f);V1.extend(v)
        die=model('Drill fixture',V1,F,'frame',root,False)
        mod=ob.modifiers.new('Web holes','BOOLEAN');mod.object=die;mod.operation='DIFFERENCE';mod.solver='EXACT'
        bpy.context.view_layer.update()
        me=bpy.data.meshes.new_from_object(ob.evaluated_get(bpy.context.evaluated_depsgraph_get()))
        if len(me.polygons)<len(holes)*18:raise ValueError('Rail drilling')
        ob.modifiers.clear();ob.data=me
        bpy.data.objects.remove(die,do_unlink=True)
    for y in stations:
        box('Web gusset',(s*411,y,891),(18,167,218),'frame',r=6)
        for dz in [-74,74]:
            for dy in [-42,42]:
                bolt('Frame fastener',(s*432,y+dy,894+dz),15,(s,0,0),root,'iron',True)
                cyl('Rivet tail',(s*414,y+dy,894+dz),9,38,'iron',root,X)
    for j in range(int((-rear-1875)/250)+1):
        y=-1875-250*j
        socket('BODY_%s_%02d'%('L' if s<0 else 'R',j),(s*392,y,1026),'body_clamp')
        if j%2==0:socket('SIDE_%s_%02d'%('L' if s<0 else 'R',j),(s*434,y,911),'side_marker',root,(s,0,0))
    for i in range(3):
        x=s*(374+i*13);z=824+i*27
        tube('Loom' if i==2 else 'Air line',[(x,373,z),(x,-1600,z),(x,rear+171,z),(s*259,rear+86,z)],6 if i<2 else 10,'hose' if i else 'brass',root)
        for y in stations:box('Line clamp',(x,y+88,z),(28,16,24),'iron',root,4)
    for y in [-1633,-601]:
        box('Cab saddle',(s*583,y,887),(339,87,95),'frame',root,8)
        cyl('Cab insulator',(s*703,y,924),38,44,'rubber',root,b=6)
        bolt('Cab mount',(s*704,y,844),18,(0,0,-1),root,'zinc',True)
    for y in [rear+105,-1930]:
        socket('POWER_'+str(s)+'_'+str(round(y)),(s*355,y,900),'air_12V')
def shaft(name,a,b,par=root):
    p=V(a);q=V(b);v=(q-p).normalized()
    between(name,p+v*61,q-v*61,48,'hub',par,64,4)
    for j,w in [(p,v),(q,-v)]:
        for i,d in [(0,82),(24,68),(70,54),(115,50)]:
            cyl('Yoke',j+w*i,d,23,'iron',par,w,b=4)
        for direction in [X,Z]:
            cyl('Universal joint',j+w*42,21,133,'nickel',par,direction,b=2)
        for i in range(6):
            angle=tau*i/6;bolt('Flange stud',j+w*12+V((67*cos(angle),0,67*sin(angle))),9,w,par)
def chassis():
    col('01 • Cadre et faisceaux')
    stations=[509,-678,-1652]+[float(y) for y in np.linspace(-2070,rear+105,round((-rear-2070)/827)+1)]
    for s in [-1,1]:rail(s,stations)
    for y in stations:
        for z in (933,992):
            box('Channel strap',(0,y,z),(817,107,10),'frame',root,3)
        box('Crossmember',(0,y-46,962),(814,12,57),'frame',root,3)
        for x in [-322,322]:
            for dy in [-25,25]:bolt('Crossmember bolt',(x,y+dy,997),12,Z,root,'iron')
    for s,k in [(-1,'L'),(1,'R')]:
        p=joint('LAMP_BAR_'+k,(s*453,rear+33,777),root,'module')
        box('Lamp bracket',(s*553,rear+47,754),(310,71,191),'dark',p,10)
        for j,m in enumerate(['tail','stop'+k,'reverse']):
            x=s*(475+94*j)
            cyl('Socket',(x,rear+29,754),46,57,'black',p,(0,-1,0),b=5)
            cyl('Lens',(x,rear+2,754),40,14,m,p,(0,-1,0),72,6)
            for r in range(6,40,5):ring('Prism',(x,rear-6,754),r,r-2,3,m,p,Y,64,.7)
        socket('LIGHT_REAR_'+k,(s*535,rear,754),'stop_turn_reverse',p,(0,-1,0))
    socket('BODY_DATUM',(0,-1778,1026),'cab_back')
    socket('PTO',(233,-935,741),'power_takeoff',root,X)
    socket('REAR_END',(0,rear,901),'tow_bar',root,(0,-1,0))
    if heavy:
        box('Gooseneck bridge',(0,-WB,1050),(985,422,48),'hub',root,12)
        box('Coupler plate',(0,-WB,1083),(427,308,19),'iron',root,7)
        lathe('Ball neck',(0,-WB,1092),[(0,53),(6,52),(12,26),(18,20),(36,19),(47,23)],'chrome',N=96)
        ell('Ball 2 5/16',(0,-WB,1157),(58.74,)*3,'chrome',N=96)
        socket('GOOSENECK_BALL_CENTER',(0,-WB,1157),'ball_58.74')
        for s in [-1,1]:
            tube('Safety chain eye',[(s*277,-WB-90,1074),(s*277,-WB-90,1126),(s*277,-WB+90,1126),(s*277,-WB+90,1074)],14,'zinc',root,6)
            for y in [-128,0,128]:
                bolt('Hitch',(s*391,-WB+y,1074),21,Z,root,'zinc',True)
    start=V((0,-1372,666));end=V((0,axles[0]+387,z0+(165 if heavy else 0)))
    count=math.ceil((end-start).length/1800)
    for i in range(count):
        a=start.lerp(end,i/count);b=start.lerp(end,(i+1)/count)
        rot=joint('DRIVE_%d'%i,a,root,'propshaft')
        shaft('Transmission',a,b,rot)
        if i<count-1:
            box('Bearing hanger',(0,b.y,(b.z+911)/2),(135,61,911-b.z),'iron',root,16)
            ring('Bearing',b,93,48,58,'rubber',root,Y,b=6)
    if heavy:shaft('Interaxle',(0,axles[0]-335,z0+165),(0,axles[-1]+377,z0))
    for s in [-1,1]:
        for z in [502,738]:
            y=-1304
            cyl('Air reservoir',(s*594,y,z),105,724,'frame',root,Y,96,53)
            for a in (-212,212):
                ring('Air band',(s*594,y+a,z),109,104,34,'nickel',root,Y,b=2)
                box('Tank stay',(s*504,y+a,z+105),(170,34,55),'iron',root,9)
            tube('Air valve pipe',[(s*594,y+360,z),(s*594,y+435,z),(s*471,y+500,779),(s*377,y+479,859)],9,'brass',root,6)
    # Main fuel and electrical modules
    y=-2147
    fuel=joint('DIESEL_TANK',(-698,y,637),root,'module')
    if heavy:
        y=-2065
        size=(435,501,427)
    else:size=(535,924,510)
    box('Diesel reservoir',(-708,y,637),size,'nickel',fuel,69,seg=11)
    for a in [-1,1]:
        dy=y+a*size[1]*.306
        for j,r,m in [(0,7,'rubber'),(9,7,'rim')]:
            tube('Tank strap',[(x-708,dy,z+637) for x,z in rr(size[0]+j,size[2]+j,66,11)],r,m,fuel,0,True,20)
        box('Fuel cradle',(-609,dy,637-size[2]/2-33),(409,51,49),'frame',fuel,8)
        box('Cradle hanger',(-449,dy,627),(45,58,533),'frame',fuel,7)
    fill=(-839,y+33,637+size[2]/2)
    cyl('Filler neck',fill,45,79,'iron',fuel,b=3)
    c=joint('DIESEL_CAP',V(fill)+V((0,0,43)),fuel,'screw_cap')
    cyl('Filler cap',rest[c],56,28,'zinc',c,b=6)
    for i in range(24):
        a=tau*i/24;cyl('Knurl',rest[c]+V((54*cos(a),54*sin(a),0)),4,20,'zinc',c,N=12)
    tube('Feed',[(-509,y,722),(-456,y,788),(-351,y+20,823),(-322,-571,824),(-306,-245,1010)],7,'hose',root,6)
    y=-2111
    box('Battery crate',(743,y,658),(514,501,412),'frame',root,21)
    for i in [-1,1]:
        box('Battery',(744,y+i*112,683),(451,207,272),'black',root,12)
        box('Latch',(1004,y+i*169,705),(21,51,122),'nickel',root,6)
        for x in [585,882]:cyl('Terminal',(x,y+i*112,837),17,44,'brass',b=4)
    box('Battery lid',(743,y,873),(536,534,47),'iron',root,14)
    for j in range(15):box('Anti-slip bead',(731,y+(j-7)*32,900),(479,9,7),'nickel',root,3)
    tube('Battery lead',[(590,y-113,849),(458,y-50,836),(382,y,826),(351,-322,834),(260,-244,1070)],10,'red',root,4)
    tube('Downpipe',[(331,139,1269),(366,-304,1010),(270,-445,575),(237,-903,500),(237,-1718,500)],45,'oil',root,6,N=36)
    cyl('Silencer',(232,-1850,489),109,787,'iron',root,Y,80,25)
    for y in [-2226,-2123,-1581,-1474]:
        ring('Muffler seam',(232,y,489),114,108,23,'nickel',root,Y,b=2)
    tube('Tailpipe',[(232,-2229,489),(480,-2307,411),(803,-2310,324),(1067,-2330,307)],49,'nickel',root,7,N=48)
    cyl('Exhaust soot',(1067,-2330,307),45,4,'black',axis=X)
def leaf(par,x,y,z,L,h,count,w):
    for j in range(count):
        length=L*(1-j*.071)
        v=[];f=[]
        v,f=bridge([[(x+dx,y+dy,z+dy*dy*h/(L*L)-j*12+dz) for dx,dz in rr(w,11.9,2.4,3)] for dy in np.linspace(-length,length,28)])
        model('Leaf %02d'%j,v,f,'spring',par,True)
def suspension():
    col('03 • Lames, balanciers, amortisseurs')
    for j,y in enumerate([0]+axles):
        par=ALL['AXLE_'+['F','A','B'][j]]
        for s in [-1,1]:
            axis=(s,0,0);x=s*(462 if j else 436)
            if not (heavy and j):
                L=534 if not j else 814
                z=z0+(99 if not j else 196)
                n=7 if not j else 9
                leaf(par,x,y,z,L,109,n,101.6)
                if j:leaf(par,x,y,z+71,511,36,4,94)
                for u in [-1,1]:
                    ey=y+u*L;ez=z+109
                    cyl('Spring eye',(x,ey,ez),37,114,'spring',par,X,b=5)
                    cyl('Silent block',(x,ey,ez),26,124,'rubber',par,X,b=4)
                    for k in [-1,1]:
                        a=x+k*65
                        between('Shackle',(a,ey,ez),(a,ey+u*32,938),18,'iron',root)
                    box('Hanger',(s*452,ey+u*32,911),(116,119,129),'frame',root,11)
                    for zz,yy in [(ez,ey),(938,ey+u*32)]:
                        cyl('Pin',(x,yy,zz),15,177,'zinc',par,X,b=2)
                        bolt('Pin lock',(x+87*s,yy,zz),21,axis,par,'iron',True)
                    if j:box('Helper pad',(x,y+u*504,856),(113,92,42),'rubber',root,10)
                for dy in [-103,103]:
                    tube('U bolt',[(x-65,y+dy,z+116),(x-65,y+dy,z0-78),(x-61,y+dy,z0-96),(x-46,y+dy,z0-106),(x+46,y+dy,z0-106),(x+61,y+dy,z0-96),(x+65,y+dy,z0-78),(x+65,y+dy,z+116)],10,'nickel',par,N=20)
                    for a in [-65,65]:bolt('Spring nut',(x+a,y+dy,z+(86 if j else 34)),17,Z,par,'zinc',True)
                box('Saddle',(x,y,z+(71 if j else 18)),(178,257,32),'hub',par,6)
                box('Bump stop',(x,y+273,775),(80,117,83),'rubber',root,19)
            else:
                box('Beam saddle',(x,y,z0-61),(167,180,251),'hub',par,24)
                cyl('Trunnion',(x,y,z0-121),62,226,'iron',par,X,b=6)
                for a in [-1,1]:
                    between('Torque rod',(s*279,y+a*54,z0+121),(s*363,y+(-480 if j==1 else 480)+a*54,854),22,'hub',par)
            a=V((s*523,y+127,z0-33));b=V((s*478,y+395,964))
            between('Damper lower',a,a.lerp(b,.57),29,'iron',par,48,6)
            between('Damper piston',a.lerp(b,.42),b,17,'chrome',par,48)
            between('Damper upper',a.lerp(b,.5),b,36,'dark',root,48,9)
            for c,parent in [(a,par),(b,root)]:
                cyl('Damper eye',c,40,61,'dark',parent,X,b=6)
                bolt('Damper bolt',c+V((32*s,0,0)),15,axis,parent)
    if heavy:
        for s,side in [(-1,'L'),(1,'R')]:
            x=s*462;y=sum(axles)/2
            o=joint('WALKING_BEAM_'+side,(x,y,z0-70),root,'equaliser')
            path=[(-738,-122),(-674,-37),(-122,26),(122,26),(674,-37),(738,-122),(669,-185),(0,-162),(-669,-185)]
            poly('Hendrickson beam',[(y+a,z0+b) for a,b in path],x-58,x+58,0,'hub',o,24,8)
            cyl('Centre bush',(x,y,z0-70),116,212,'iron',o,X,b=10)
            cyl('Equaliser cap',(x+s*117,y,z0-70),82,47,'zinc',o,X,b=6)
            box('Trunnion pedestal',(x,y,z0+71),(177,292,358),'frame',root,32)
            leaf(root,x,y,z0+266,579,106,10,126)
            for j in range(8):
                a=tau*j/8;bolt('Cap bolt',(x+s*142,y+60*sin(a),z0-70+60*cos(a)),11,(s,0,0),o)
def engine():
    col('02 • Diesel et boîte')
    eng=joint('ENGINE',(0,47,930),root,'powerpack')
    box('Crankcase',(0,23,1057),(496,784,533),'block',eng,53,seg=9)
    box('Oil pan',(0,23,746),(418,693,184),'oil',eng,47)
    box('Head gasket',(0,23,1304),(433,814,31),'dark',eng,11)
    box('Head',(0,23,1345),(426,810,88),'block',eng,15)
    for i in range(6):
        y=-304+i*130
        box('Rocker cover',(0,y,1421),(305,123,79),'nickel',eng,27,seg=8)
        bolt('Head bolt',(0,y,1460),15,Z,eng,'oil')
        for s in [-1,1]:
            cyl('Frost plug',(s*248,y,1017),34,10,'brass',eng,X,b=3)
            for z in [873,1091,1282,1343]:
                bolt('Block fastener',(s*(249 if z<1300 else 212),y,z),11,(s,0,0),eng)
            tube('Port',[(s*191,y,1344),(s*264,y,1320),(s*296,y,1229)],35,'oil' if s==1 else 'iron',eng,7,N=24)
        tube('Injection line',[(-289,-193+29*i,1081),(-306,y,1260),(-236,y,1380),(-167,y,1394)],5,'brass',eng,6)
    for s in [-1,1]:
        cyl('Manifold',(s*295,27,1227),53,728,'oil' if s==1 else 'iron',eng,Y,b=13)
        cyl('Filter',(s*310,17,987),61,173,'rim',eng,b=9)
        ring('Filter band',(s*310,17,1044),64,59,35,'red',eng)
        box('Engine support',(s*324,197,900),(191,147,66),'iron',eng,13)
    cyl('Turbo volute',(324,146,1241),115,157,'iron',eng,Y,96,47)
    cyl('Inlet',(324,240,1241),67,74,'nickel',eng,Y,b=10)
    box('Injection pump',(-283,-130,1081),(122,347,139),'iron',eng,18)
    for x,z,r in [(0,947,97),(-225,1165,58),(202,1159,60),(0,1208,79)]:
        cyl('Pulley',(x,441,z),r,57,'hub',eng,Y,80,8)
        bolt('Pulley lock',(x,470,z),17,Y,eng)
    tube('Accessory belt',[(0,454,851),(-80,454,895),(-275,454,1130),(-262,454,1215),(0,454,1286),(240,454,1205),(254,454,1142),(71,454,888)],11,'rubber',eng,5,True)
    tube('Coolant',[(135,331,1329),(168,424,1422),(252,522,1409),(326,526,1377)],32,'hose',eng,8,N=32)
    for x in [-515,515]:box('Radiator support',(x,522,1058),(52,129,706),'hub',root,13)
    lathe('Allison converter',(0,-351,813),[(0,245),(52,248),(149,225),(217,191),(261,191)],'iron',eng,(0,-1,0),96)
    box('Automatic case',(0,-880,738),(399,632,389),'nickel',eng,69)
    box('Sump',(0,-897,539),(399,563,67),'oil',eng,19)
    for j in range(9):
        y=-656-j*60
        box('Gearbox rib',(0,y,738),(417,13,398),'iron',eng,6)
        for s in [-1,1]:bolt('Pan bolt',(s*173,y,506),10,(0,0,-1),eng)
    lathe('Extension',(0,-1173,666),[(0,147),(72,135),(168,86),(205,86)],'iron',eng,(0,-1,0))
    box('Power takeoff',(201,-935,741),(67,189,151),'hub',eng,8)
def build():
    chassis();suspension();engine()
