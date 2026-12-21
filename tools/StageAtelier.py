"""Stage the OASIS workshop. Source archives stay intact, including in sparse checkouts.
All generated dimensions use metres in the OASIS tangent frame (Y up).
"""
import json, math, struct, sys, shutil, tempfile, zipfile, hashlib
from pathlib import Path
from math import pi, sin, cos, sqrt
from MaterializeRuntimePackage import materialize

ROOT=Path(__file__).resolve().parents[1]
KIT=ROOT/'assets/packs/oasis_mg2_v1/geometry'
def pad(b,fill=b'\0'): return b+fill*(-len(b)%4)
def save(p,j,b):
    h=pad(json.dumps(j,separators=(',',':')).encode(),b' ')
    b=pad(b)
    p.write_bytes(struct.pack('<4sIIII',b'glTF',2,28+len(h)+len(b),len(h),0x4e4f534a)+h+struct.pack('<I4s',len(b),b'BIN\0')+b)
def source(p,b,edit):
    n=struct.unpack_from('<I',b,12)[0]
    j=json.loads(b[20:20+n])
    edit(j)
    save(p,j,b[n+28:])
def rigid(j):
    j.pop('animations',None)
def add(a,b):return tuple(x+y for x,y in zip(a,b))
def sub(a,b):return tuple(x-y for x,y in zip(a,b))
def mul(a,s):return tuple(x*s for x in a)
def cross(a,b):return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])
def unit(a):return mul(a,1/max(1e-12,math.hypot(*a)))
def flip(a):return a[0],a[1],-a[2]
def mat(name,rgb,metal=0.,rough=.44,glow=None,alpha=1.):
    m=dict(name=name,pbrMetallicRoughness=dict(baseColorFactor=[*rgb,alpha],metallicFactor=metal,roughnessFactor=rough))
    if glow:m['emissiveFactor']=glow
    if alpha<1:m.update(alphaMode='BLEND',doubleSided=True)
    return m
materials=[
    mat('Inox poli',(.78,.8,.81),.98,.085),mat('Inox brosse',(.48,.49,.5),.93,.22),
    mat('Cuivre',(.86,.36,.15),.93,.2),mat('Bakelite',(.015,.012,.01),.1,.28),
    mat('Ivoire',(.85,.75,.54),.08,.28),mat('Email bleu',(.022,.114,.28),.32,.17),
    mat('Rouge',(.58,.025,.012),.09,.3),mat('Laiton',(.7,.42,.1),.95,.18),
    mat('Cedre',(.3,.125,.042),0,.78),mat('Sequoia',(.18,.065,.027),0,.75),
    mat('Vert foret',(.036,.102,.087),.56,.31),mat('Source',(.21,.54,.64),.08,.055,None,.44),
    mat('Verre coupe',(.45,.85,.78),.1,.045,None,.45),mat('Fil du verre',(.52,.86,.74),.46,.07),
    mat('Lampe',(.85,.64,.37),0,.22,[1.,.84,.51]),mat('Pates',(.9,.57,.125),0,.62),
    mat('Porcelaine',(.89,.87,.79),0,.21),mat('Graphite',(.064,.067,.061),.05,.75),
    mat('Bleu RF',(.04,.105,.38),0,.52),mat('Braise',(.99,.22,.013),0,.4,[1.,.23,.01]),
    mat('Planche',(.48,.26,.1),0,.68),mat('Terre',(.21,.12,.052),0,.91)]
class Model:
    def __init__(self):self.parts={}
    def mesh(self,name,m,pts,faces,normals=None):
        v,n,t=self.parts.setdefault((name,m),([],[],[]))
        if normals is None:
            for f in faces:
                a,b,c=[pts[i] for i in f[:3]]
                norm=unit(cross(sub(b,a),sub(c,a)))
                if not math.hypot(*norm):continue
                for k in range(1,len(f)-1):
                    i=len(v);v.extend([a,pts[f[k]],pts[f[k+1]]]);n.extend([norm]*3);t.extend((i,i+2,i+1))
        else:
            i=len(v);v.extend(pts);n.extend(normals)
            for a,b,c in faces:t.extend([a+i,c+i,b+i])
    def surface(self,name,m,rings,reverse=False):
        h,w=len(rings),len(rings[0]);norms=[];faces=[]
        for j,row in enumerate(rings):
            for i,p in enumerate(row):
                a=j*w+i;b=j*w+(i+1)%w
                d=sub(row[(i+1)%w],row[i-1]);e=sub(rings[min(h-1,j+1)][i],rings[max(j-1,0)][i])
                norms.append(unit(cross(e,d) if reverse else cross(d,e)))
                if j+1<h:
                    faces.extend([(a,a+w,b),(b,a+w,b+w)] if reverse else [(a,b,a+w),(b,b+w,a+w)])
        self.mesh(name,m,sum(rings,[]),faces,norms)
    def lathe(self,name,m,at,profile,sides=80):
        self.surface(name,m,[[add(at,(r*cos(2*pi*i/sides),y,-r*sin(2*pi*i/sides))) for i in range(sides)] for r,y in profile])
    def pipe(self,name,m,path,r,sides=20):
        rings=[];u=None
        for i,p in enumerate(path):
            d=unit(sub(path[min(len(path)-1,i+1)],path[max(0,i-1)]))
            if u is None:u=unit(cross(d,(0,1,0) if abs(d[1])<.92 else (1,0,0)))
            v=unit(cross(d,u));u=cross(v,d)
            rad=r[i] if isinstance(r,list) else r
            rings.append([add(p,mul(add(mul(u,cos(2*pi*k/sides)),mul(v,sin(2*pi*k/sides))),rad)) for k in range(sides)])
        self.surface(name,m,rings)
    def slab(self,name,m,at,size,rad=.003):
        x,y,z=[v*.5 for v in size];r=min(rad,x*.92,y*.92,z*.92)
        rings=[]
        for w,s in [(-z,r*.15),(-z+r*.23,r*.68),(-z+r,r),(z-r,r),(z-r*.23,r*.68),(z,r*.15)]:
            row=[]
            for j,(a,b) in enumerate(((1,1),(-1,1),(-1,-1),(1,-1))):
                for k in range(4):
                    t=(j+k/3)*pi/2
                    row.append(add(at,(a*(x-r)+s*cos(t),b*(y-r)+s*sin(t),w)))
            rings.append(row)
        self.surface(name,m,rings)
        for rr in [rings[0][::-1],rings[-1]]:
            self.mesh(name,m,rr,[list(range(len(rr)))])
    def write(self,d):
        js=dict(asset={'version':'2.0','generator':'OASIS Atelier'},materials=materials,meshes=[],nodes=[],bufferViews=[],accessors=[],scene=0)
        buf=bytearray()
        def acc(values,vec):
            i=len(js['accessors']);b=struct.pack('<'+('f' if vec else 'I')*(len(values)*(3 if vec else 1)),*(([x for p in values for x in flip(p)] if vec else values)))
            js['bufferViews'].append(dict(buffer=0,byteOffset=len(buf),byteLength=len(b)))
            buf.extend(b)
            a=dict(bufferView=i,componentType=5126 if vec else 5125,count=len(values),type='VEC3' if vec else 'SCALAR')
            if vec:
                xyz=list(zip(*(flip(p) for p in values)));a.update(min=list(map(min,xyz)),max=list(map(max,xyz)))
            js['accessors'].append(a);return i
        for (id,m),(v,n,t) in self.parts.items():
            js['nodes'].append(dict(name=id,mesh=len(js['meshes'])))
            js['meshes'].append(dict(primitives=[dict(attributes=dict(POSITION=acc(v,True),NORMAL=acc(n,True)),indices=acc(t,False),material=m)]))
        js.update(scenes=[dict(nodes=list(range(len(js['nodes']))))],buffers=[dict(byteLength=len(buf))])
        save(d/'fittings.glb',js,buf)
def build(d):
    g=Model();lat,pipe,box=g.lathe,g.pipe,g.slab
    O=(0,0,0)
    # Drawn steel with a rolled lip, copper sandwich base and two spun bands.
    lat('pot',1,O,[(.0001,.005),(.081,.005),(.095,.006),(.103,.009),(.108,.015),(.11,.025),(.11,.113),(.111,.12),(.114,.122),(.115,.124),(.114,.126),(.111,.127),(.108,.125),(.107,.118),(.107,.024),(.103,.017),(.097,.014),(.0001,.014)],160)
    lat('pot',2,O,[(.001,.001),(.092,.001),(.099,.003),(.101,.008),(.1,.009)],144)
    for y in [.028,.032,.115,.122]:
        lat('pot',0,O,[(.1099,y),(.11055,y+.0004),(.1108,y+.001),(.1098,y+.0018)],144)
    for s in [-1,1]:
        for z in [-.024,.024]:
            pipe('pot',0,[(s*.103,.085,z),(s*.115,.085,z),(s*.121,.088,z)],[.009,.009,.006],32)
        pipe('pot',0,[(s*(.115+.05*sin(pi*i/40)),.086+.013*sin(pi*i/40),.024*cos(pi*i/40)) for i in range(41)],.006,32)
        for z in [-.019,.019]:
            pipe('pot',1,[(s*.108,.085,z),(s*.105,.085,z),(s*.104,.085,z)],[.006,.005,.0002])
    for i in range(1,6):
        pipe('pot',0,[(-.012,.015+i*.016,.106),(.012,.015+i*.016,.106)],.00055,8)
    # Enamel kettle, tapered spout, lid, insulating handle.
    lat('kettle',5,O,[(.001,0),(.088,0),(.1,.004),(.108,.014),(.113,.052),(.112,.071),(.104,.102),(.086,.13),(.063,.143),(.057,.15),(.053,.15),(.051,.144)],128)
    lat('kettle',0,O,[(.061,.146),(.063,.151),(.06,.154),(.028,.161),(.006,.162)],112)
    lat('kettle',3,O,[(.01,.16),(.012,.168),(.019,.171),(.02,.179),(.016,.184),(.001,.185)])
    pipe('kettle',0,[(0,.041+.12*(i/32)**1.55,.068+.118*i/32) for i in range(33)],[.035-.018*(i/32) for i in range(33)],48)
    for a,b,m,r in [(0,40,0,.008),(9,31,3,.015)]:
        pipe('kettle',m,[(.095*cos(i*pi/40),.108+.141*sin(i*pi/40),0) for i in range(a,b+1)],r,32)
    # Replace only the surface of the original shallow insert. Keep the
    # kitchenette body, drawers and their actual brass pulls.
    for x,w in [(-.95,.52),(.47,1.48)]:box('counter',4,(x,.83,0),(w,.054,.64),.008)
    for z in [-.255,.255]:box('counter',4,(-.48,.83,z),(.42,.054,.13))
    rings=[]
    for x,z,y in [(.223,.201,.855),(.224,.202,.862),(.219,.198,.866),(.205,.185,.867),(.2,.18,.861),(.195,.175,.85),(.19,.17,.74),(.18,.16,.718),(.16,.14,.708),(.12,.10,.706),(.042,.042,.703)]:
        def curve(v):return math.copysign(abs(v)**.24,v)
        rings.append([(-.48+x*curve(cos(i*pi/64)),y,-z*curve(sin(i*pi/64))) for i in range(128)])
    g.surface('counter',1,rings)
    lat('counter',0,(-.48,.703,0),[(.0001,0),(.047,0),(.047,.002),(.035,.002),(.034,0)],64)
    lat('stopper',3,(-.48,.706,0),[(.038,0),(.036,.008),(.014,.009),(.009,.016),(.014,.02),(.001,.021)])
    lat('counter',0,(-.48,.856,.231),[(.042,0),(.042,.006),(.04,.012),(.026,.019),(.026,.11),(.02,.128),(.016,.135)])
    pipe('counter',0,[(-.48,.958+.244*sin(i*pi/64),.111+.12*cos(i*pi/64)) for i in range(60)],.015,48)
    lat('counter',0,(-.48,1.005,-.005),[(.017,0),(.018,.005),(.018,.024),(.016,.029),(.015,.032)])
    lat('counter',3,(-.48,1.004,-.005),[(.016,0),(.016,.001),(.001,.001)],32)
    for x,col in [(-.667,6),(-.293,18)]:
        lat('counter',0,(x,.856,.234),[(.035,0),(.035,.005),(.029,.012),(.019,.021),(.015,.054)])
        tag='hot' if col==6 else 'cold'
        lat(tag,0,O,[(.016,-.02),(.021,-.012),(.018,.011),(.011,.016),(.001,.016)])
        lat(tag,col,O,[(.011,.015),(.01,.018),(.001,.019)],36)
        for i in range(4):
            a=i*pi/2
            pipe(tag,0,[(k*cos(a),0,k*sin(a)) for k in [.01,.037,.045,.051,.054]],[.009,.008,.011,.008,.0001],28)
    # Hand tools, tapered ground bevel and riveted walnut scales.
    for side in [-1,1]:
        box('knife',9,(side*.008,0,-.007),(.014,.031,.135),.006)
        for z in [-.05,0,.04]:
            pipe('knife',7,[(side*.014,0,z),(side*.0158,0,z),(side*.016,0,z)],[.003,.003,.0001])
        pipe('pliers',6,[(side*(.043-.029*(i/20)**1.6),0,i*.006-.061) for i in range(21)],.012,24)
        pipe('pliers',1,[(side*.015,0,.055),(side*.004,0,.095),(-side*.012,0,.11),(-side*.006,0,.151)],[.012,.016,.012,.004])
        for j in range(7):box('pliers',0,(side*.005,0,.116+j*.004),(.006,.014,.0016))
    lat('pliers',0,(0,0,.095),[(.012,-.019),(.013,.017),(.01,.019),(.001,.019)])
    for sign in [-1,1]:
        for i in range(30):
            def row(i):
                t=i/30;z=.05+.225*t
                return [(0,-.032+.052*t**3,z),(sign*.0018,-.024+.044*t**3,z),(sign*.002,.02,z)]
            a,b=row(i),row(i+1)
            f=[[0,1,4,3],[1,2,5,4]]
            g.mesh('knife',0 if i%2==0 else 1,a+b,f if sign>0 else [q[::-1] for q in f])
    # Shared liquid, drip, scored surface, cable and glass shard profiles.
    lat('liquid',11,O,[(.001,0),(.99,0),(1,.001),(.98,.002),(.96,.001),(.0001,.001)],72)
    g.surface('pool',11,[[(r*curve(cos(i*pi/64)),y,-r*curve(sin(i*pi/64))) for i in range(128)]
                         for r,y in [(1,.0018),(.981,.0004),(.96,0),(.0001,0)]])
    for k,r in enumerate([.009,.008,.007]):
        pipe('stream'+str(k),11,[(.0009*sin(i*.25+k),-i/48,.0006*cos(i*.3+k)) for i in range(49)],[r*(1+.085*sin(i*.88+k*2.09))/(1+i/52) for i in range(49)])
    for key,m in [('hose_line',10),('power',6),('rf',18),('copper',2),('rubber',3),('glint',14),('splash',11)]:
        pipe(key,m,[(-.5,0,0),(.5,0,0)],.5,10)
    # A narrow V in the tangent plane, with opposite bevel normals. A
    # single instance spans a continuous part of a cut, including its ends.
    for key,m in [('nick',20),('gouge',9),('scar',1)]:
        row=[(-.46,.07),(-.34,.41),(0,0),(.34,.41),(.46,.07)]
        g.mesh(key,m,[(x,y,z) for x in [-.5,.5] for z,y in row],[[i,i+1,i+6,i+5] for i in range(4)])
    for key,m in [('soil',21),('drop',11),('lamp',14),('bulb',16)]:
        lat(key,m,O,[(max(.0001,.5*sin(i*pi/24)),-.5*cos(i*pi/24)) for i in range(25)],48)
    # Thin glass, polished edge. One sharp point remains outside the pinch pose.
    a=[(-.037,0,-.032),(.025,0,-.026),(.033,0,.012),(.006,0,.098),(-.019,0,.047)]
    b=[add(p,(0,.004,0)) for p in a]
    g.mesh('shard',12,a+b,[[0,1,2,3,4],[9,8,7,6,5]])
    g.mesh('shard',13,a+b,[[i,i+5,5+(i+1)%5,(i+1)%5] for i in range(5)])
    # Kitchen bay with individual cedar courses, battens, bolts, eaves and tin roof.
    for i in range(22):
        for x,w in ([(.42,5.32)] if i<10 or i>=18 else [(-1.66,1.16),(1.61,2.94)]):
            box('porch',8 if i%3 else 9,(x,.059+.114*i,.475),(w,.112,.10),.005)
    for x in [-1.61,3.10]:
        for z in [-1.82,.46]:
            box('porch',8,(x,1.27,z),(.136,2.54,.136),.007)
            box('porch',10,(x,.079,z),(.15,.158,.15))
            for h in [.04,.127,2.31,2.39]:
                pipe('porch',1,[(x,h,z-.072),(x,h,z-.085),(x,h,z-.086)],[.012,.009,.001],10)
        box('porch',9,(x,2.45,-.65),(.16,.19,2.64),.008)
    for z in [-1.82,-.9,.46]:box('porch',8,(.745,2.56,z),(5.21,.15,.144),.008)
    for i in range(34):
        x=-2.48+i*.178
        box('porch',10,(x,2.655,-.65),(.179,.04,2.94))
        box('porch',10,(x-.079,2.68,-.65),(.016,.032,2.94),.007)
    # Twin steel saddles support the tools against the siding.
    for x in [-5.,-4.76,-4.51]:
        for sign in [-1,1]:
            pipe('porch',1,[(x+sign*.03,.64,z) for z in (-1.35,-1.56,-1.61)]+[(x+sign*.03,.663,-1.62)],.005)
    # Strain relief on the two exposed lengths of cable.
    for x in [1.29,2.09]:
        for y in [1.13,1.33]:
            box('porch',1,(x,y,.386),(.067,.094,.087),.009)
            for h in [-.031,.031]:pipe('porch',0,[(x,y+h,.345),(x,y+h,.337)],.005)
    # Task light, canopy, suspension cable, spun shade.
    pipe('porch',3,[(.27,2.59,-.74),(.27,2.28,-.74)],.006)
    lat('porch',10,(.27,2.18,-.74),[(.16,0),(.16,.006),(.155,.012),(.04,.097),(.028,.108),(.028,.14),(.001,.14)])
    box('porch',9,(2.13,.836,.01),(1.76,.062,.69),.009)
    for x in [1.38,2.86]:
        for z in [-.25,.29]:box('porch',8,(x,.41,z),(.081,.82,.081))
    # Flame ring sits inside the existing grate.
    lat('coil',19,O,[(.094,0),(.096,.002),(.093,.004),(.088,.003),(.088,0)])
    for m,key in [(15,'pasta'),(19,'cheese')]:
        for i in range(82):
            a=i*2.4;r=.0097*sqrt(i)
            pipe(key,m,[(r*cos(a)+.009*cos(k*.3),.003*sin(i)+.01*sin(k*.3),r*sin(a)+k*.0007) for k in range(10)],.0028,8)
    lat('plate',16,O,[(.001,0),(.075,0),(.127,.017),(.127,.024),(.078,.009),(.001,.009)])
    box('dinner',18,O,(.143,.211,.052))
    box('dinner',15,(0,-.035,-.026),(.131,.071,.002))
    letters={'K':['101','101','110','101','101'],'D':['110','101','101','101','110']}
    for i,ch in enumerate('KD'):
        for y,line in enumerate(letters[ch]):
            for x,v in enumerate(line):
                if v=='1':box('dinner',16,(-.044+.051*i+.013*x,.079-y*.013,-.027),(.013,.013,.002))
    g.write(d)

def stage(cache):
    def package(name):
        path=ROOT/'patches'/name
        return path if path.exists() else materialize(ROOT,'patches/'+name,cache)
    shed=package('PATCH-016-cabanon-1994.zip')
    trim=package('PATCH-009-boiseries-residentielles.zip')
    def asset(path):
        return path if path.is_file() else materialize(ROOT,path.relative_to(ROOT).as_posix(),cache)
    kit=asset(KIT/'kitchenette_base01.glb')
    rangefile=asset(KIT/'gas_range01.glb')
    crt=asset(ROOT/'assets/office1994/CRT14_Vista_Ivoire.glb')
    rock=asset(KIT/'rock_cluster01.glb')
    h=hashlib.sha256()
    for p in (Path(__file__),shed,trim,kit,rangefile,crt,rock):h.update(p.read_bytes())
    cache.mkdir(parents=True,exist_ok=True)
    dest=cache/h.hexdigest()[:20]
    if (dest/'fittings.glb').is_file():return dest
    tmp=Path(tempfile.mkdtemp(dir=cache))
    try:
        with zipfile.ZipFile(shed) as z:
            for tag in ['pelle','fourche','hache','seau','tuyau','raccords','cabanon']:
                def parts(j):
                    rigid(j)
                    def rename(i,prefix):
                        node=j['nodes'][i]
                        if 'mesh' in node:node['name']=prefix+node.get('name','')
                        for k in node.get('children',[]):rename(k,prefix)
                    for i,n in enumerate(j['nodes']):
                        if n.get('name')=='TUYAU_NOZZLE':rename(i,'nozzle_')
                        if n.get('name')=='CABANON_DOOR':rename(i,'hinge_')
                        if n.get('name')=='SEAU_EAU':
                            for child in n.get('children',[]):j['nodes'][child].pop('mesh',None)
                source(tmp/(tag+'.glb'),z.read(tag+'.glb'),parts)
        with zipfile.ZipFile(trim) as z:
            name='kit/fenetre_1219x914_colonial.gltf'
            j=json.loads(z.read(name));rigid(j)
            raw=z.read('kit/'+j['buffers'][0].pop('uri'))
            save(tmp/'window.glb',j,raw)
        def open_sink(j):
            for n in j['nodes']:
                if n.get('name') in ('tap','spout','sink_rim','sink_basin','countertop'):n.pop('mesh',None)
                if n.get('name')=='cabinet_body':n['scale']=[1,.85,1]
        source(tmp/'kitchen.glb',kit.read_bytes(),open_sink)
        for p in (rangefile,crt,rock):shutil.copyfile(p,tmp/p.name)
        build(tmp)
        try:tmp.rename(dest)
        except OSError:
            if not (dest/'fittings.glb').is_file():raise
    finally:
        if tmp.exists():shutil.rmtree(tmp)
    return dest
if __name__=='__main__':print(stage(Path(sys.argv[1]).resolve()))
