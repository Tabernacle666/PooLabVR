from core import *
width=274 if heavy else 257
offset=168.15 if heavy else 163.58
dualX=907.
z0=radius
hubX=1017.27+offset-56
# Master tread sector. Each rib is split by an oblique sipe. The four main
# channels zigzag and have a constant open bottom to avoid touching blocks.
def treadmesh():
    v=[];f=[]
    step=tau/88
    W=width*.415;depth=15.08 if heavy else 14.29
    nx,ny=(6,6) if draft else (21,19)
    limits=[-W,-.605*W,-.209*W,.209*W,.605*W,W]
    for i in range(5):
        for j in range(2):
            start=len(v)
            def point(u,t,drop=0,spread=0):
                k=t*.5+j*.5+.036*(u-.5)*(-1 if i%2 else 1)+.018*sin(u*tau)
                ang=(k+.004*(1-2*t))*step
                def edge(q):
                    return limits[q]+(0 if q in [0,5] else 2.55*math.cos(tau*k+pi*(q%2))+.48*sin(tau*3*k))
                x=(edge(i)+(4.9 if i else 0)-spread)*(1-u)+(edge(i+1)-(4.9 if i<4 else 0)+spread)*u
                x+=.8*sin(pi*u)*sin(k*tau)
                a=abs(x/W)
                r=radius-5.8*a*a-5.3*a**12-drop
                # precise blended break on shoulders and sipe edges
                r-=.9*(abs(2*t-1)**12)+1.16*(abs(2*u-1)**14)
                return (x,r*sin(ang),r*cos(ang))
            # axial by circumferential crown patch
            for a in range(nx+1):
                for b in range(ny+1):v.append(point(a/nx,b/ny))
            for a in range(nx):
                for b in range(ny):
                    p=start+a*(ny+1)+b;f.append((p,p+ny+1,p+ny+2,p+1))
            uv=([(a,0) for a in range(nx)]+[(nx,b) for b in range(ny)]+
                [(a,ny) for a in range(nx,0,-1)]+[(0,b) for b in range(ny,0,-1)])
            prev=[start+a*(ny+1)+b for a,b in uv]
            for dr,dx in [(1.1,.27),(2,.45),(3.8,.52),(depth-2,1.31),(depth-.95,1.74),(depth+.3,2.25),(depth+1.75,2.6)]:
                row=[]
                for a,b in uv:
                    row.append(len(v));v.append(point(a/nx,b/ny,dr,dx))
                f.extend((prev[q],row[q],row[(q+1)%len(row)],prev[(q+1)%len(row)]) for q in range(len(row)))
                prev=row
            f.append(tuple(reversed(prev)))
    return data('G159 • ten swept, siped blocks',v,f,'tread',True,False)
def tire():
    if 'tread' not in CACHE:CACHE['tread']=treadmesh()
    base=V((0,0,0))
    q=joint('TIRE_PATTERN',O)
    r=radius;w=width*.5
    # Curved carcass from bead to crown. Rounded bead and drop centre.
    pts=[(0,r-(15.08 if heavy else 14.29)),(.29*w,r-15.9),(.57*w,r-17.4),(.73*w,r-20),(.81*w,r-24),(.862*w,r-30),(.913*w,r-43),(.97*w,r-71),(w,417 if not heavy else 424),(.994*w,391),(.967*w,370),(.915*w,347),(.84*w,321),(.8*w,304),(.81*w,297),(.75*w,286),(.66*w,286),(.64*w,296),(.706*w,318),(.79*w,363),(.818*w,399),(.77*w,r-62),(.68*w,r-48),(.5*w,r-40),(0,r-37)]
    full=pts+[(-x,y) for x,y in pts[-2:0:-1]]
    section=[tuple(p) for p in cat(full,2 if draft else 5,True)]
    lathe('Carcass',O,section,'tire',q,X,512,True)
    for j in range(88):
        place('Tread sector',CACHE['tread'],O,q,(-tau*j/88,0,0))
    for s in [-1,1]:
        for z,rim0 in [(361,.958),(369,.97),(377,.986),(383,.99),(441,.993),(445,.987),(452,.976),(459,.966)]:
            if heavy and z>380:z+=9
            lathe('Mould bead',(s*(w*rim0),0,0),[(1.65*cos(i*tau/10),z+1.65*sin(i*tau/10)) for i in range(10)],'raised',q,X,384,True)
        for string,angle,sz in [('GOODYEAR',0,55),('UNISTEEL',pi,41),('11R22.5  H' if heavy else '10R22.5  F',pi/2,26),('G159A' if heavy else 'G159',-pi/2,38)]:
            for j,ch in enumerate(string):
                if ch==' ':continue
                a=angle-s*(j-(len(string)-1)/2)*sz*.82/412
                # text tangent, raised off sidewall
                rr0=415 if not heavy else 423
                rot=Matrix((V((0,s*cos(a),-s*sin(a))),V((0,sin(a),cos(a))),V((s,0,0)))).transposed().to_quaternion()
                font('Vulcanised legend',ch,(s*(w-.25),rr0*sin(a),rr0*cos(a)),sz,'raised',q,rot,1.83,.28)
        for j in range(76):
            a=(j+.2)*tau/76
            if abs(sin(2*a))<.74:continue
            box('Sidewall serration',(s*(w-.15),414*sin(a),414*cos(a)),(3.1,3.4,44),'raised',q,1.25,(-a,0,0))
    return q
def perforated():
    # Disc modelled on the positive X side of the tyre. Mount face at +offset.
    t=11.94 if heavy else 9.65
    h=offset
    prof=[(h,110.745),(h,188),(h-2,194),(h-10,200),(h-22,204),(h-49,213),(h-86,230),(h-109,250),(h-117,263),(h-119,271),(h-149,271),(h-149,261),(h-128,259),(h-122,250),(h-95,223),(h-65,208),(h-36,198),(h-23,193),(h-t,186),(h-t,110.745)]
    # Reverse winding for +X as axis.
    wheel=lathe('Stamped Budd disc',O,list(reversed(prof)),'rim',root,X,256,True)
    import bmesh
    def cutter(p,r1,r2,L,rot):
        bm=bmesh.new()
        bmesh.ops.create_cone(bm,cap_ends=True,segments=20 if draft else 64,radius1=1,radius2=1,depth=1)
        for v in bm.verts:
            x,y,z=v.co;v.co=(V(p)+rot@V((z*L,x*r1,y*r2)))*.001
        return bm
    bm=bmesh.new()
    for j in range(12):
        a=j*tau/10 if j<10 else (j-10)*pi+pi/10
        r=142.875 if j<10 else 222
        if j<10:b=cutter((h,r*cos(a),r*sin(a)),14.985,14.985,70,Matrix.Identity(3))
        else:b=cutter((h-59,r*cos(a),r*sin(a)),22,57,214,Matrix.Rotation(a,3,'X'))
        temp=bpy.data.meshes.new('ream');b.to_mesh(temp);b.free();bm.from_mesh(temp);bpy.data.meshes.remove(temp)
    temp=bpy.data.meshes.new('Punch');bm.to_mesh(temp);bm.free()
    ob=place('Cutting die',temp,O,root)
    mod=wheel.modifiers.new('Perçages Budd','BOOLEAN');mod.object=ob;mod.operation='DIFFERENCE';mod.solver='EXACT'
    bpy.context.view_layer.update();dg=bpy.context.evaluated_depsgraph_get()
    me=bpy.data.meshes.new_from_object(wheel.evaluated_get(dg))
    wheel.modifiers.clear();bpy.data.objects.remove(ob,do_unlink=True)
    if len(me.polygons)<128:raise ValueError('Disc Boolean')
    fillet(me,1.1,3,.72)
    for f in me.polygons:f.use_smooth=abs(f.normal.x)<.995
    bpy.data.objects.remove(wheel,do_unlink=True)
    return me
def clone(master,n,p,par,rot=O):
    o=joint(n,p,par,'carrier')
    o.rotation_quaternion=quat(rot)
    for ob in patterns[master]:
        du=place(n+'.'+ob.name[:28],ob.data,p,o,ob.rotation_quaternion,ob.scale)
        du.location=ob.location
    return o
patterns={}
def disc():
    q=joint('WHEEL_PATTERN',O)
    half=104.775 if heavy else 95.25
    shape=[(-half-15,305),(-half-12,309),(-half-6,309),(-half-1,306),(-half+3,297),(-half+9,287),(-half+38,280),(-half+55,279),(-half+66,265),(-half+72,263),(4,263),(15,273),(22,279),(half-38,280),(half-9,287),(half-4,296),(half-1,304),(half+5,309),(half+11,309),(half+15,305)]
    lathe('15 degree rim',O,shape+[(x,r-8) for x,r in shape[::-1]],'rim',q,X,320,True)
    place('Budd pierced disc',perforated(),O,q,orient(X))
    for side in [-1,1]:
        lathe('Safety bead',(side*(half+9),0,0),[(3.8*cos(i*tau/12),300+3.8*sin(i*tau/12)) for i in range(12)],'zinc',q,X,320,True)
    tube('Valve stem',[(16,253,78),(48,237,76),(89,224,72),(138,213,68),(161,212,66)],5,'brass',q,6)
    cyl('Valve cap',(162,212,66),7,15,'black',q,X,b=1)
    return q
def build():
    col('04 • Pneumatiques | matrices')
    t=tire();d=disc()
    for ob in (t,d):patterns[ob]=list(ob.children)
    for axle,y in enumerate([0]+axles):
        front=axle==0;tag=['F','A','B'][axle]
        col('0%d • Train '%(5+axle)+tag)
        carrier=joint('AXLE_'+tag,(0,y,z0),root,'axle')
        if front:
            # Dropped I beam
            for z in [-46,46]:
                tube('Forged flange',[(x,y,z0+z-78*min(1,(944-abs(x))/210)) for x in range(-935,936,55)],22,'iron',carrier,N=24)
            path=[(-937,39),(-825,-3),(-722,-33),(722,-33),(825,-3),(937,39),(937,-53),(806,-98),(695,-125),(-695,-125),(-806,-98),(-937,-53)]
            poly('Beam web',[(x,z+z0) for x,z in path],y-17,y+17,1,'iron',carrier,6)
            between('Track rod',(-844,y-199,z0-42),(844,y-199,z0-42),21,'iron',carrier)
        else:
            cyl('Drive axle',(0,y,z0),86,1728,'iron',carrier,X,96,10)
            ell('Rockwell housing',(0,y,z0),(528,455 if axle==1 else 393,464),'hub',carrier,N=88)
            cyl('Final drive flange',(0,y+134,z0),211,46,'iron',carrier,Y,128,9)
            lathe('Pinion carrier',(0,y+154,z0),[(0,184),(25,173),(77,160),(122,113),(213,97),(235,72)],'hub',carrier,Y,96)
            for j in range(16):
                a=j*pi/8;bolt('Carrier bolt',(193*cos(a),y+157,z0+193*sin(a)),13,Y,carrier)
            if heavy and axle==1:
                box('Power divider',(0,y+121,z0+133),(293,366,212),'iron',carrier,76)
                cyl('Transfer shaft',(0,y,z0+165),57,691,'hub',carrier,Y,b=9)
        for s,k in [(-1,'L'),(1,'R')]:
            tag2=tag+k;axis=(s,0,0)
            face=1017.27+offset if front else dualX
            pc=face-(offset if front else 0)
            kd=joint('KNUCKLE_'+tag2,(s*899,y,z0),carrier,'steer') if front else carrier
            if front:
                cyl('Kingpin',(s*899,y,z0),39,273,'hub',kd,b=8)
                between('Steering arm',(s*912,y,z0-72),(s*844,y-199,z0-42),28,'hub',kd)
                cyl('Spindle',(s*967,y,z0),65,257,'iron',kd,X,b=4)
            rot=joint('ROLL_'+tag2,(s*pc,y,z0),kd,'spin')
            for outer in ([False] if front else [False,True]):
                flip=-s if outer else s
                x=s*(face+(offset if outer else -offset))
                label=tag2+('O' if outer else 'I' if not front else '')
                seat=joint('RIM_'+label,(x,y,z0),rot,'wheel')
                clone(t,'TYRE_'+label,(x,y,z0),seat)
                clone(d,'DISC_'+label,(x,y,z0),seat,((pi if outer else 0)+(pi/5 if flip<0 else 0),0,0 if flip>0 else pi))
            plane=face-(9.65 if not heavy else 11.94) if not front else face
            cyl('Brake drum',(s*(plane-155),y,z0),207,161,'oil',rot,X,128,12)
            ring('Drum rib',(s*(plane-221),y,z0),215,202,17,'iron',rot,X,112,3)
            lathe('Hub',(s*plane,y,z0),[(-147,119),(-103,156),(-43,158),(-36,180),(-26,181),(-20,119),(-9,108),(37,100),(91,89),(107,84)],'hub',rot,axis,112)
            if front:
                cyl('Oil cap',(s*(plane+103),y,z0),68,39,'zinc',rot,axis,80,8)
                cyl('Oil window',(s*(plane+124),y,z0),42,7,'oil',rot,axis,64,2)
                cyl('Plug',(s*(plane+130),y,z0),17,13,'red',rot,axis,b=4)
            else:
                cyl('Axle flange',(s*(plane+106),y,z0),103,24,'hub',rot,axis,b=5)
            for j in range(10):
                a=tau*j/10;dy,dz=cos(a),sin(a)
                if not front:
                    cyl('Budd inner cap nut',(s*(face+3),y+142.875*dy,z0+142.875*dz),14.4,48,'nickel',rot,axis,b=1.8)
                p=(s*(face+(0 if front else (11.94 if heavy else 9.65))),y+142.875*dy,z0+142.875*dz)
                bolt('Budd '+('front' if front else 'outer'),p,21,axis,rot,'zinc',True)
            for j in range(8):
                a=tau*j/8;r=55 if front else 79
                bolt('Hub cap fastener',(s*(plane+(123 if front else 119)),y+r*cos(a),z0+r*sin(a)),8 if front else 11,axis,rot,m='nickel',thread=True)
            bx=748 if front else 484
            cyl('Air chamber',(s*bx,y-157,z0+36),77,137,'dark',kd,Y,b=18)
            ring('Chamber band',(s*bx,y-157,z0+36),82,73,14,'zinc',kd,Y,b=3)
            between('Actuator',(s*bx,y-91,z0+36),(s*bx,y+31,z0+36),11,'zinc',kd)
            between('Slack arm',(s*bx,y+31,z0+36),(s*bx,y+12,z0-49),18,'iron',kd)
            tube('Air hose',[(s*bx,y-229,z0+41),(s*(bx-82),y-260,697),(s*403,y-244,812),(s*362,y-142,856)],8,'hose',kd,7)
    for src in [t,d]:
        for ob in patterns[src]:bpy.data.objects.remove(ob,do_unlink=True)
        del pivots[src.name];bpy.data.objects.remove(src,do_unlink=True)
