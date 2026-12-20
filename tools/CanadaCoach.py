"""Portable F256 school coach when the private 013 Blender studio is absent.
Dimensions in glTF metres. Front axle at zero, forward is -Z. No dependencies.
"""
import json, struct, sys
from pathlib import Path
from math import sin,cos,pi

nodes=[]; meshes=[]; materials=[]; views=[]; accessors=[]; data=bytearray()
def paint(name,col,metal=0):
    materials.append(dict(name=name,pbrMetallicRoughness=dict(baseColorFactor=[*col,1],metallicFactor=metal,roughnessFactor=.55)))
    return len(materials)-1
yellow=paint('School bus yellow',(.97,.48,.025));black=paint('Rubber',(.022,.022,.019))
iron=paint('Steel',(.29,.32,.33),.65);red=paint('Stop',(.83,.021,.01))
white=paint('Reflector',(.95,.94,.85));green=paint('Vinyl',(.061,.13,.092))
def acc(values,n):
    i=len(views);start=len(data)
    for v in values:data.extend(struct.pack('<'+('I' if n==1 else 'f'*n),*v))
    views.append(dict(buffer=0,byteOffset=start,byteLength=len(data)-start))
    a=dict(bufferView=i,componentType=5125 if n==1 else 5126,count=len(values),type='SCALAR' if n==1 else 'VEC3')
    if n==3:a.update(min=list(map(min,zip(*values))),max=list(map(max,zip(*values))))
    accessors.append(a);return i
def primitive(roundShape):
    points=[];normals=[];indices=[]
    def face(p,n):
        k=len(points);points.extend(p);normals.extend([n]*len(p))
        for j in range(2,len(p)):indices.extend([(k,),(k+j-1,),(k+j,)])
    if roundShape:
        def ring(x,t):return (x,.5*cos(t),.5*sin(t))
        for i in range(40):
            a=i*pi/20;b=a+pi/20;m=(a+b)*.5
            face([ring(-.5,a),ring(-.5,b),ring(.5,b),ring(.5,a)],(0,cos(m),sin(m)))
            for s in (-1,1):face([(s*.5,0,0),ring(s*.5,s*a),ring(s*.5,s*b)],(s,0,0))
    else:
        for axis in range(3):
            for s in (-1,1):
                def turn(t):return t[-axis:]+t[:-axis]
                face([turn((.5*s,.5*y,.5*z*s)) for y,z in [(-1,-1),(1,-1),(1,1),(-1,1)]],turn((s,0,0)))
    return dict(attributes=dict(POSITION=acc(points,3),NORMAL=acc(normals,3)),indices=acc(indices,1))
for shape in (False,True):
    prim=primitive(shape)
    for i in range(len(materials)):meshes.append(dict(primitives=[dict(**prim,material=i)]))
def node(name,parent=0,pos=(0,0,0)):
    k=len(nodes);nodes.append(dict(name=name,translation=pos))
    if k:nodes[parent].setdefault('children',[]).append(k)
    return k
def part(parent,col,p,size,wheel=False,angle=0):
    k=node('Coach_'+str(len(nodes)),parent,p)
    nodes[k].update(mesh=col+(len(materials) if wheel else 0),scale=size)
    if angle:nodes[k]['rotation']=[0,0,sin(angle/2),cos(angle/2)]
node('FORD_F256');body=node('BUS_BODY_ROOT');nose=node('TILT_FRONT',0,(0,.8,-.95))
part(0,black,(0,.59,4),(1.08,.28,9.64))
part(body,iron,(0,1.01,5.14),(2.43,.12,9.57))
part(body,yellow,(0,2.96,5.12),(2.51,.16,9.64))
part(nose,yellow,(0,.34,.71),(1.49,.64,1.41))
part(nose,black,(0,.34,-.01),(1.22,.5,.04))
for i in range(8):part(nose,iron,(0,.13+.058*i,-.04),(1.17,.026,.05))
part(0,black,(0,.55,-1.1),(2.43,.23,.18))
part(body,black,(0,.62,9.94),(2.44,.26,.2))
part(body,yellow,(0,1.17,9.86),(2.46,1.1,.09))
part(body,black,(0,2.28,9.85),(.06,1.19,.12))
for z in (.38,9.84):
    part(body,yellow,(0,2.76,z),(2.46,.33,.13))
    part(body,black,(0,2.74,z),(.99,.22,.14))
    for i in range(11):part(body,yellow,(-.4+.08*i,2.74,z),(.049,.12,.15))
    for x in (-1.06,-.82,.82,1.06):part(body,red if abs(x)>1 else yellow,(x,2.75,z),(.18,.18,.19))
part(body,black,(0,2.08,.38),(.06,1.12,.067))
part(body,yellow,(0,1.29,.39),(2.46,.59,.15))
for s,t in [(-1,'L'),(1,'R')]:
    for a,z in [('F',0.),('A',6.5024)]:
        pivot=node('KNUCKLE_F'+t if a=='F' else 'REAR_'+t,0,(s*.975,.5095,z))
        roll=node('ROLL_'+a+t,pivot)
        for off in ([0,-s*.255] if a=='A' else [0]):
            part(roll,black,(off,0,0),(.249,1.019,1.019),True)
        part(roll,iron,(s*.126,0,0),(.047,.63,.63),True)
        part(roll,black,(s*.153,0,0),(.018,.43,.43),True)
        part(roll,yellow,(s*.17,0,0),(.068,.24,.24),True)
        for i in range(8):part(roll,iron,(s*.18,.16*cos(i*pi/4),.16*sin(i*pi/4)),(.055,.041,.041),True)
    part(nose,yellow,(s*.949,.365,.92),(.494,.16,1.89))
    part(nose,white,(s*.922,.316,-.05),(.31,.17,.09))
    part(nose,yellow,(s*.953,.016,.12),(.472,.57,.38))
    part(body,black,(s*1.36,2.07,.22),(.13,.37,.18))
    part(body,iron,(s*1.28,1.94,.24),(.24,.045,.045))
    start=.4 if s<0 else 1.53
    for lo,hi,h,y in [(start,9.87,.62,1.38),(start,5.91,.59,.762),(7.11,9.87,.59,.762)]:
        part(body,yellow,(s*1.19,y,(lo+hi)*.5),(.082,h,hi-lo))
    for y in (1.11,1.43,1.68,2.64):part(body,black,(s*1.239,y,(start+9.88)*.5),(.035,.067,9.88-start))
    for j in range(11):
        z=1.54+.83*j
        part(body,yellow,(s*1.19,2.18,z),(.11,1.,.103))
        if j<10:
            part(body,black,(s*1.21,2.19,z+.415),(.05,.045,.765))
            part(body,green,(s*.73,1.435,z+.43),(.855,.12,.45))
            part(body,green,(s*.73,1.71,z+.643),(.855,.58,.099))
        if j<3:part(body,red,(s*.99,.96+j*.22,9.94),(.16,.15,.08))
    part(body,yellow,(s*1.19,2.19,.42),(.12,1.12,.118))
    if s>0:part(body,black,(s*1.19,2.22,1.01),(.05,.05,1.04))
window=node('BUS_DRIVER_WINDOW',body,(-1.2,2.,.95))
for y in (-.27,.22,.58):part(window,black,(0,y,0),(.045,.034,1.04))
for z in (-.52,.52):part(window,black,(0,.15,z),(.045,.87,.035))
for j in range(2):
    leaf=node('BUS_ENTRY_LEAF_'+str(j+1),body,(1.23,1.53,.475+j*1.02))
    z=.25 if not j else -.25
    for y in (-.9,0,1.):part(leaf,black,(0,y,z),(.055,.10,.5))
    for p in (0,2*z):part(leaf,black,(0,0,p),(.06,2.02,.075))
stop=node('BUS_STOP_ARM',body,(-1.26,1.79,2.42))
part(stop,white,(0,0,.326),(.055,.55,.55));part(stop,red,(0,0,.326),(.077,.504,.504))
for i in range(4):part(stop,white,(0,0,.18+.095*i),(.081,.105,.052))
part(body,green,(-.5,1.31,1.45),(.57,.19,.6))
part(body,green,(-.5,1.58,1.77),(.56,.71,.14))
part(body,black,(-.39,1.52,.62),(1.52,.34,.39))
steer=node('STEERING',body,(-.5,1.66,1.05))
for i in range(32):
    t=i*pi/16
    part(steer,black,(.234*sin(t),.234*cos(t),0),(.055,.033,.041),False,-t)
part(steer,iron,(0,0,0),(.45,.039,.035))
for x,name in [(-.67,'NEEDLE_SPEED'),(-.42,'NEEDLE_RPM')]:
    part(body,iron,(x,1.56,.827),(.18,.18,.021))
    part(node(name,body,(x,1.56,.843)),red,(0,.032,0),(.008,.064,.009))
doc=dict(asset=dict(version='2.0'),scene=0,scenes=[dict(nodes=[0])],nodes=nodes,materials=materials,
    meshes=meshes,bufferViews=views,accessors=accessors,buffers=[dict(byteLength=len(data))])
js=json.dumps(doc,separators=(',',':')).encode();js+=b' '*(-len(js)%4)
raw=struct.pack('<4sIIII',b'glTF',2,28+len(js)+len(data),len(js),0x4e4f534a)+js+struct.pack('<II',len(data),0x004e4942)+data
Path(sys.argv[1]).write_bytes(raw)
