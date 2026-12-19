"""GX390 pour le 48 po. OASIS. Blender 4.3+, unités SI, X droite Y avant Z haut.
build_engine(parent) attend BRC_GX390 à l'axe du vilebrequin, pose libre.
Aucun contexte UI, aucune texture externe. Pivots animables BRC_CRANK (+Y)
et BRC_THROTTLE (+Z), toutes les autres pièces regroupées par matériau.
"""
import bpy
from math import pi, cos, sin, radians
from mathutils import Vector, Matrix, Euler


def build_engine(parent):
    col = parent.users_collection[0] if parent.users_collection else bpy.context.scene.collection
    I = Matrix.Identity(3)
    R = lambda axis, angle: Matrix.Rotation(radians(angle), 3, axis)
    X, Y, Z = [Vector(v) for v in ((1,0,0),(0,1,0),(0,0,1))]
    def pivot(name, at):
        o=bpy.data.objects.new(name,None)
        col.objects.link(o)
        o.parent=parent
        o.location=at
        o.empty_display_size=.014
        return o
    crank=pivot("BRC_CRANK",(0,0,0))
    crank["axis"]="Y"
    throttle=pivot("BRC_THROTTLE",(-.108,-.118,.135))
    throttle["axis"]="Z"
    throttle["travel_deg"]=36.
    palette={}
    def paint(key,color,m,r):
        mat=bpy.data.materials.new("GX390_"+key)
        mat.diffuse_color=(*color,1)
        mat.metallic=m
        mat.roughness=r
        mat.use_nodes=True
        bsdf=mat.node_tree.nodes.get("Principled BSDF")
        for n,v in [("Base Color",(*color,1)),("Metallic",m),("Roughness",r)]:
            bsdf.inputs[n].default_value=v
        palette[key]=mat
    paint("Rouge",(.57,.014,.008),.17,.31)
    paint("Ivoire",(.81,.765,.644),.14,.34)
    paint("Fonte",(.32,.34,.35),.72,.48)
    paint("Alu",(.52,.542,.545),.68,.30)
    paint("Noir",(.024,.029,.034),.42,.37)
    paint("Gomme",(.008,.009,.011),.02,.68)
    paint("Acier",(.165,.184,.204),.80,.32)
    paint("Laiton",(.55,.31,.089),.70,.37)
    paint("Orange",(.88,.22,.009),.07,.41)
    paint("Blanc",(.92,.92,.895),.03,.32)
    paint("Brun",(.129,.072,.042),.55,.61)
    groups={}
    def poly(mat,vertices,faces,smooth=(),owner=parent):
        vs,fs,sm=groups.setdefault((owner,mat),([],[],set()))
        off=len(vs)
        sm.update(i+len(fs) for i in smooth)
        vs.extend(tuple(v) for v in vertices)
        fs.extend(tuple(off+i for i in f) for f in faces)
    # Profiles consist of rings in the local XY plane. The shape is extruded up Z.
    def stack(mat,levels,at,rot=I,owner=parent,smooth=False):
        n=len(levels[0])
        base=Vector(at)
        vs=[base+rot@Vector(v) for ring in levels for v in ring]
        faces=[tuple(reversed(range(n))),tuple(range(len(vs)-n,len(vs)))]
        for k in range(len(levels)-1):
            for i in range(n):
                a=k*n+i
                b=k*n+(i+1)%n
                faces.append((a,b,b+n,a+n))
        poly(mat,vs,faces,range(2,len(faces)) if smooth else (),owner)
    def box(mat,at,d,r=0,bevel=0,rot=I,owner=parent,steps=2):
        x,y,z=[v*.5 for v in d]
        r=min(r,x*.99,y*.99)
        bevel=min(bevel,z*.8,r*.9)
        def ring(h,t):
            if r==0:
                return [(a*x,b*y,h) for a,b in ((1,1),(-1,1),(-1,-1),(1,-1))]
            vs=[]
            for k,(a,b) in enumerate(((1,1),(-1,1),(-1,-1),(1,-1))):
                for j in range(steps+1):
                    q=(k+j/steps)*pi/2
                    vs.append((a*(x-r)+(r-t)*cos(q),b*(y-r)+(r-t)*sin(q),h))
            return vs
        levels=[ring(-z,0),ring(z,0)]
        if bevel:
            levels=[ring(-z,bevel),ring(-z+bevel,0),ring(z-bevel,0),ring(z,bevel)]
        stack(mat,levels,at,rot,owner)
    def pin(mat,a,b,r,n=12,r2=None,owner=parent):
        a,b=Vector(a),Vector(b)
        v=b-a
        h=v.length
        unit=v.normalized()
        # Avoid a 180 degree quaternion ambiguity when pointing down.
        rot=Z.rotation_difference(unit).to_matrix()
        def ring(t,z):return [(t*cos(i*2*pi/n),t*sin(i*2*pi/n),z) for i in range(n)]
        stack(mat,[ring(r,0),ring(r if r2 is None else r2,h)],a,rot,owner,n>8)
    def shaft(mat,x,z,y0,y1,r,n=20,r2=None,owner=parent):
        pin(mat,(x,y0,z),(x,y1,z),r,n,r2,owner)
    def tube(mat,pts,r,n=8,owner=parent):
        pts=list(map(Vector,pts))
        levels=[]
        u=None
        for j,v in enumerate(pts):
            w=(pts[min(len(pts)-1,j+1)]-pts[max(0,j-1)]).normalized()
            if u is None:u=Z if abs(w.z)<.93 else Y
            u=(u-w*u.dot(w)).normalized()
            t=w.cross(u)
            levels.append([v+r*(u*cos(2*pi*i/n)+t*sin(2*pi*i/n)) for i in range(n)])
        stack(mat,levels,(0,0,0),I,owner,True)
    def ring(mat,at,outer,inner,h,n=32,rot=I,owner=parent):
        vs=[]
        for i in range(n):
            q=i*2*pi/n
            for r,z in ((outer,-h/2),(outer,h/2),(inner,h/2),(inner,-h/2)):
                vs.append(Vector(at)+rot@Vector((r*cos(q),r*sin(q),z)))
        faces=[]
        for i in range(n):
            for j in range(4):
                k,l=i*4,(i+1)%n*4
                faces.append((k+j,l+j,l+(j+1)%4,k+(j+1)%4))
        poly(mat,vs,faces,range(0,len(faces),2),owner)
    def bolt(x,z,y,sign=1,r=.006):
        shaft("Acier",x,z,y,y+sign*.0018,r*1.32,10)
        shaft("Alu",x,z,y+sign*.0018,y+sign*.0068,r,6)
    def label(mat,s,at,w,h):
        curve=bpy.data.curves.new("GX_print","FONT")
        curve.body=s
        curve.align_x='CENTER'
        curve.align_y='CENTER'
        curve.resolution_u=3
        curve.fill_mode="FRONT"
        o=bpy.data.objects.new("GX_print",curve)
        col.objects.link(o)
        bpy.context.view_layer.update()
        mesh=bpy.data.meshes.new_from_object(o.evaluated_get(bpy.context.evaluated_depsgraph_get()))
        pts=[v.co for v in mesh.vertices]
        xmin=min(v.x for v in pts); xmax=max(v.x for v in pts)
        ymin=min(v.y for v in pts); ymax=max(v.y for v in pts)
        vs=[(at[0]+w*((v.x-xmin)/(xmax-xmin)-.5),at[1],at[2]+h*((v.y-ymin)/(ymax-ymin)-.5)) for v in pts]
        poly(mat,vs,[p.vertices[:] for p in mesh.polygons])
        bpy.data.meshes.remove(mesh)
        bpy.data.objects.remove(o,do_unlink=True)
        bpy.data.curves.remove(curve)
    # Cast sump and projecting lugs. Bottom contact at -133 mm.
    box("Fonte",(0,0,-.111),(.211,.171,.038),.019,.004)
    for side in (-1,1):
        box("Alu",(.092*side,0,-.126),(.049,.201,.014),.008,.002)
        for y in (-.081,.081):
            x=.098*side
            pin("Acier",(x,y,-.119),(x,y,-.115),.011)
            pin("Alu",(x,y,-.115),(x,y,-.107),.008,6)
    shaft("Fonte",0,0,-.086,.081,.108,36,.102)
    shaft("Acier",0,0,.081,.084,.099,32)
    shaft("Alu",0,0,.084,.094,.099,32,.09)
    shaft("Fonte",0,0,.094,.11,.048,32,.039)
    shaft("Alu",0,0,.11,.115,.033,32)
    shaft("Gomme",0,0,.115,.116,.021,24)
    for i in range(9):
        a=i*40
        q=radians(a)
        x,z=sin(q)*.094,cos(q)*.094
        shaft("Fonte",x,z,.064,.098,.013,12,.011)
        bolt(x,z,.098)
        box("Fonte",(.065*sin(q),.099,.065*cos(q)),(.008,.014,.064),rot=R('Y',a))
    # PTO key, keyway detail and visible axial tapped end.
    shaft("Acier",0,0,.115,.188,.0127,28,owner=crank)
    shaft("Alu",0,0,.188,.18985,.01285,24,.0125,crank)
    shaft("Gomme",0,0,.18985,.19,.005,16,owner=crank)
    box("Alu",(0,.157,.013),(.00635,.054,.0038),owner=crank)
    # Inclined cylinder, machined fin edges, valve cover and OHV lettering.
    bank=R('Y',-56)
    base=Vector((-.057,.003,.033))
    def B(x,y,z):return base+bank@Vector((x,y,z))
    box("Fonte",B(0,0,.068),(.118,.138,.136),.016,.005,bank)
    for i in range(9):
        t=.029+i*.0113
        box("Alu",B(0,0,t),(.155-.001*i,.157,.004),.018,rot=bank)
    box("Fonte",B(0,0,.142),(.147,.15,.04),.021,.006,bank)
    for i in range(4):
        box("Alu",B(0,0,.131+i*.008),(.153,.168,.003),.018,rot=bank)
    box("Acier",B(0,0,.166),(.12,.11,.005),.018,rot=bank)
    box("Alu",B(0,0,.18),(.119,.109,.026),.027,.008,bank,steps=4)
    box("Fonte",B(0,0,.194),(.086,.073,.005),.019,rot=bank)
    for i in (-1,1):
        for j in (-1,1):
            pin("Acier",B(i*.043,j*.036,.192),B(i*.043,j*.036,.199),.0055,6)
    for x in (-.028,0,.028):
        box("Alu",B(x,0,.197),(.008,.055,.003),.002,rot=bank)
    # Plug, porcelain, ignition harness and cast drain.
    pin("Alu",B(0,-.075,.138),B(0,-.093,.138),.012,6)
    pin("Ivoire",B(0,-.093,.138),B(0,-.113,.138),.006)
    tube("Gomme",[B(0,-.109,.138),B(0,-.124,.138),B(.01,-.131,.136),(-.132,-.131,.085),(-.097,-.104,.064)],.006)
    bolt(.072,-.106,-.081,-1,.009)
    tube("Fonte",[(.081,-.06,-.049),(.114,-.062,-.051),(.133,-.082,-.031)],.017,12)
    shaft("Orange",.134,-.03,-.083,-.105,.02,16)
    box("Orange",(.134,-.106,-.03),(.043,.013,.009),rot=R('Y',-24))
    # Flywheel shroud and red steel scroll, black vented recoil basket.
    shaft("Rouge",0,0,-.067,-.14,.127,48,.12)
    shaft("Rouge",0,0,-.14,-.153,.12,48,.106)
    box("Rouge",(-.037,-.108,.07),(.181,.08,.093),.019,.009)
    box("Rouge",(.088,-.114,.006),(.086,.067,.157),.014,.007)
    shaft("Gomme",0,0,-.153,-.154,.097,48)
    face=R('X',90)
    for i in range(20):
        q=18*i
        box("Rouge",(-.065*sin(radians(q)),-.157,.065*cos(radians(q))),(.010,.005,.042),rot=R('Y',-q-21))
    ring("Noir",(0,-.16,0),.098,.086,.019,48,face)
    for radius in (.084,.074,.064,.054):
        ring("Noir",(0,-.179+(radius-.054)*.26,0),radius+.0022,radius-.0022,.007,48,face)
    for i in range(32):
        q=i*360/32
        x,z=-sin(radians(q)),cos(radians(q))
        box("Noir",(.070*x,-.174,.070*z),(.004,.006,.048),rot=R('Y',-q)@R('X',-15))
    shaft("Noir",0,0,-.157,-.182,.054,48,.047)
    shaft("Rouge",0,0,-.182,-.184,.043,48)
    shaft("Noir",0,0,-.184,-.185,.040,48)
    ring("Alu",(0,-.1828,0),.0456,.0443,.0024,48,face)
    label("Blanc","HONDA",(0,-.1852,.016),.049,.009)
    label("Blanc","GX390",(0,-.1852,-.003),.068,.016)
    label("Rouge","OHV",(0,-.1852,-.021),.03,.008)
    for i in range(3):
        q=radians(i*120-15)
        x,z=.103*cos(q),.103*sin(q)
        shaft("Noir",x,z,-.14,-.16,.014,12)
        bolt(x,z,-.16,-1)
    # Recoil T-grip, front oil alert and kill switch.
    tube("Gomme",[(-.066,-.165,.065),(-.087,-.166,.083),(-.104,-.176,.110)],.009)
    box("Gomme",(-.104,-.176,.112),(.086,.026,.023),.008,.005,R('Y',-25))
    box("Noir",(.108,-.148,.044),(.05,.016,.065),.006,.002)
    shaft("Ivoire",.108,.044,-.156,-.158,.019,24)
    shaft("Rouge",.108,.044,-.158,-.169,.015,24)
    box("Rouge",(.108,-.173,.044),(.009,.009,.032),rot=R('Y',24))
    box("Orange",(.108,-.157,.019),(.03,.002,.006))
    # Tank brackets and pressed steel upper/lower shells with a folded flange.
    for x in (-.032,.112):
        box("Acier",(x,-.006,.111),(.025,.182,.078),.004,.002)
    box("Ivoire",(.059,-.011,.183),(.243,.219,.091),.033,.019,steps=5)
    box("Ivoire",(.059,-.011,.247),(.243,.219,.074),.036,.019,steps=5)
    box("Ivoire",(.059,-.011,.216),(.250,.226,.008),.036,.002,steps=5)
    pin("Acier",(.092,-.014,.282),(.092,-.014,.292),.037,32)
    pin("Noir",(.092,-.014,.291),(.092,-.014,.306),.046,40,.042)
    pin("Gomme",(.092,-.014,.306),(.092,-.014,.309),.032,32)
    ring("Alu",(.092,-.014,.286),.044,.036,.003,40)
    ring("Acier",(.092,-.014,.308),.031,.028,.002,40)
    for i in range(20):
        q=radians(i*18)
        box("Noir",(.092+.044*cos(q),-.014+.044*sin(q),.298),(.005,.006,.011),rot=R('Z',i*18))
    box("Noir",(.066,-.121,.246),(.125,.002,.032))
    label("Ivoire","HONDA",(.066,-.1223,.246),.105,.019)
    # Tank saddle and rubber isolators on both sides of the red shroud.
    for x in (-.032,.112):
        for side in (-1,1):
            box("Acier",(x,side*.086-.006,.132),(.038,.028,.017),.004,.002)
            pin("Gomme",(x,side*.086-.006,.14),(x,side*.086-.006,.15),.015)
            bolt(x,.132,side*.10-.006,side,.005)
    # Rear exhaust box with black heat shield, bright separators and a dark tailpipe.
    tube("Brun",[B(.022,.067,.132),(-.163,.086,.133),(-.152,.094,.17),(-.136,.083,.193)],.018,14)
    box("Acier",(-.151,.046,.213),(.144,.078,.105),.015,.007)
    box("Noir",(-.151,.044,.273),(.155,.118,.013),.012,.003)
    box("Noir",(-.151,.044,.154),(.155,.118,.013),.012,.003)
    for x in (-.222,-.080):
        box("Noir",(x,.044,.213),(.012,.115,.119),.004,.002)
    for side in (-1,1):
        for j in range(9):
            box("Noir",(-.15,.044+.054*side,.165+.012*j),(.14,.009,.006),rot=R('X',-24*side))
    for i in range(8):
        box("Acier",(-.15,-.003+.013*i,.28),(.113,.005,.002))
    for x in (-.213,-.087):
        bolt(x,.261,.099)
    pin("Brun",(-.222,.045,.224),(-.25,.045,.224),.018,16)
    pin("Gomme",(-.25,.045,.224),(-.2502,.045,.224),.014,16)
    # Air box, retaining stud, carburetor, mechanical throttle and service levers.
    pin("Fonte",(-.141,-.078,.108),(-.141,-.078,.189),.028,16)
    pin("Alu",(-.141,-.078,.076),(-.141,-.078,.108),.022,16,.028)
    pin("Laiton",(-.141,-.078,.069),(-.141,-.078,.076),.009,6)
    box("Noir",(-.155,-.081,.216),(.155,.117,.098),.029,.011,steps=4)
    box("Gomme",(-.155,-.081,.263),(.161,.123,.015),.029,.004,steps=4)
    box("Noir",(-.155,-.081,.278),(.157,.119,.024),.028,.007,steps=4)
    for z in [.186,.20,.214,.228,.242]:
        box("Gomme",(-.155,-.14,z),(.096,.003,.004))
    pin("Alu",(-.155,-.081,.29),(-.155,-.081,.302),.0055,8)
    box("Acier",(-.155,-.081,.301),(.032,.009,.006),.002)
    pin("Laiton",(-.108,-.118,.116),(-.108,-.118,.134),.006,12)
    pin("Alu",(0,0,0),(0,0,.008),.007,8,owner=throttle)
    box("Acier",(.027,0,.003),(.057,.008,.004),owner=throttle)
    box("Gomme",(.054,0,.006),(.016,.014,.010),.003,owner=throttle)
    box("Ivoire",(-.15,-.131,.149),(.059,.012,.008))
    tube("Gomme",[(-.141,-.09,.095),(-.115,-.107,.079),(-.065,-.091,.091),(-.044,-.064,.128),(-.044,-.055,.15)],.004)
    tube("Laiton",[(-.107,-.114,.127),(-.089,-.105,.128),(-.050,-.095,.127),(-.03,-.084,.131)],.0019)
    # Static governor spring between the fixed bracket and the return linkage.
    box("Acier",(-.028,-.107,.124),(.009,.040,.025),.002,.001)
    for x in (-.108,-.028):
        shaft("Acier",x,.127,-.116,-.133,.0026,10)
    winding=[(-.108,-.128,.127),(-.099,-.128,.127),(-.096,-.125,.127)]
    for i in range(131):
        t=2*pi*i/10
        winding.append((-.094+.052*i/130,-.128+.003*cos(t),.127+.003*sin(t)))
    winding.extend([(-.040,-.125,.127),(-.037,-.128,.127),(-.028,-.128,.127)])
    tube("Alu",winding,.00076,6)
    # Geometry is authored in the local frame of the respective pivot.
    for (owner,key),(vs,faces,sm) in groups.items():
        name=owner.name+"_"+key
        mesh=bpy.data.meshes.new(name)
        mesh.from_pydata(vs,[],faces)
        mesh.materials.append(palette[key])
        mesh.update()
        for i in sm:mesh.polygons[i].use_smooth=True
        obj=bpy.data.objects.new(name,mesh)
        col.objects.link(obj)
        obj.parent=owner
    return crank,throttle
