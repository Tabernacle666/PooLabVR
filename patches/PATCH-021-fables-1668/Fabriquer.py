"""Build the original meshes and printable surfaces for the 1668 book."""
import argparse
from pathlib import Path
import json
import math
import struct
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageOps, ImageFilter

cli = argparse.ArgumentParser()
cli.add_argument('reference', type=Path)
cli.add_argument('font', type=Path)
cli.add_argument('--output', type=Path)
args = cli.parse_args()
source = Path(__file__).parent
out = args.output or source
out.mkdir(parents=True,exist_ok=True)
rng = np.random.default_rng(1668)
W, H = 960, 1320

# Fine and broad variation have independent scales, like paper and tanning.
def cloud(size, coarse):
    w,h=size
    src=Image.fromarray(rng.integers(20,236,(coarse,coarse),dtype=np.uint8))
    return (np.asarray(src.resize(size,Image.Resampling.BICUBIC),dtype=float)-127)/75

def paper(index):
    y,x=np.mgrid[-1:1:complex(H),-1:1:complex(W)]
    edge=np.maximum(abs(x),abs(y))**9
    noise=cloud((W,H),10)*4+cloud((W,H),3)*(8+index%3*2)
    base=np.array([232,215-index%3,176-index%4*3])+noise[:,:,None]
    base-=edge[:,:,None]*np.array([14,18,24])
    base+=rng.normal(0,1.5,(H,W,1))
    return Image.fromarray(np.uint8(np.clip(base,0,255)))

def ink(im,source,box):
    src=Image.open(source).convert('L')
    dark=ImageOps.autocontrast(src,cutoff=(1,4))
    mask=dark.point(lambda x:max(0,min(240,int(243-x*.99))))
    content=mask.point(lambda x:255 if x>52 else 0).getbbox()
    if content: mask=mask.crop(content)
    mask.thumbnail((box[2]-box[0],box[3]-box[1]),Image.Resampling.LANCZOS)
    im.paste((49,35,21),((box[0]+box[2]-mask.width)//2,(box[1]+box[3]-mask.height)//2),mask)

def print_page(index, topic, lines, numeral, engraving=None):
    im=paper(index)
    draw=ImageDraw.Draw(im)
    def label(text,y,size):
        draw.text((W//2,y),text,font=ImageFont.truetype(str(args.font),size),
                  anchor='mt',fill=(48,33,21))
    if index==1:
        ink(im,args.reference/'0.png',(110,105,850,1215))
    elif index>1:
        label(numeral,80,37)
        if len(topic)<47:
            label(topic,134,62 if len(topic)<25 else 52)
        else:
            label('La Grenouille qui se veut faire',130,50)
            label('aussi grosse que le Bœuf',180,50)
        if engraving is not None:
            ink(im,args.reference/f'{engraving}.png',(198,250,762,740))
        else:
            size=49
            for line in lines:
                size=min(size,int(size*805/max(805,ImageFont.truetype(str(args.font),size).getlength(line))))
            font=ImageFont.truetype(str(args.font),size)
            for row,line in enumerate(lines):
                draw.text((92,238+42*row),line,font=font,fill=(44,31,21))
        label(str(index+1),1190,35)
    im.save(out/f'page-{index:02}.jpg',quality=88,optimize=True,subsampling=0)

print_page(0,'',[],'')
print_page(1,'',[],'')
for i,block in enumerate((source/'Fables.txt').read_text(encoding='utf-8').strip().split('\n\n')):
    title,*poem=block.splitlines()
    numeral=f'F A B L E   {("I","II","III")[i]}'
    print_page(2+2*i,title,[],numeral,i+1)
    print_page(3+2*i,title,poem,numeral)

def detail(name,color,size,form,strength):
    w,h=size
    y,x=np.mgrid[-1:1:complex(h),-1:1:complex(w)]
    cr=cloud(size,18)
    grains=rng.normal(0,1,(h,w))
    field=cloud(size,5)*.65+cr*.6
    edge=np.maximum(abs(x),abs(y))**6
    if form=='leather':
        pores=(grains>1.35)*(grains-1.35)
        relief=cr*.22+grains*.09-pores*.7
        rgb=np.array(color)+field[:,:,None]*[22,16,11]+edge[:,:,None]*[22,16,9]-pores[:,:,None]*[11,9,6]
    else:
        striation=np.sin(2*math.pi*(y*86+.24*field))+.5*np.sin(2*math.pi*y*151)
        relief=cr*.08+striation*.22+grains*.1
        rgb=np.array(color)+field[:,:,None]*[10,10,13]+striation[:,:,None]*[9,10,10]
        jasper=np.clip((cloud(size,88)+.45*grains-.90)*.50,0.,.69)
        rgb=rgb*(1-jasper[:,:,None])+jasper[:,:,None]*[144,67,46]
    Image.fromarray(np.uint8(np.clip(rgb,0,255))).save(out/f'{name}.jpg',quality=91,optimize=True)
    gy,gx=np.gradient(relief)
    normal=np.stack((-gx*strength,gy*strength,np.ones((h,w))),axis=-1)
    normal/=np.linalg.norm(normal,axis=-1)[:,:,None]
    Image.fromarray(np.uint8(np.clip((normal+1)*127.5,0,255))).save(out/f'{name}-normal.jpg',quality=90,subsampling=0,optimize=True)

def leather_maps():
    size=(1536,2048)
    w,h=size
    y,x=np.mgrid[-1:1:complex(h),-1:1:complex(w)]
    grain=rng.normal(0,1,(h,w))
    fine=cloud(size,310)
    scale=cloud(size,61)
    broad=cloud(size,13)
    dark_mottle=np.minimum(0,cloud(size,29)+.30)**2
    edge=np.maximum(abs(x),abs(y))**12
    rub=.58*edge + .32*np.maximum(0,scale)**2*edge
    pores=np.maximum(0.,grain-1.02)**1.2
    value=7*grain+20*fine+20*scale+23*broad-67*dark_mottle-17*pores
    base=np.array([100,60,31])+value[:,:,None]*[1,.82,.55]+rub[:,:,None]*[46,32,17]
    Image.fromarray(np.uint8(np.clip(base,0,255))).save(out/'veau.jpg',quality=89,optimize=True)
    heights=fine*.75+scale*.4+grain*.09-pores*.55
    gy,gx=np.gradient(heights)
    normal=np.stack((-gx*1.27,gy*1.27,np.ones((h,w))),axis=-1)
    normal/=np.linalg.norm(normal,axis=-1)[:,:,None]
    Image.fromarray(np.uint8(np.clip((normal+1)*127.5,0,255))).save(
        out/'veau-normal.jpg',quality=86,subsampling=0,optimize=True)

leather_maps()
detail('tranche',(198,173,126),(512,512),'paper',.50)

def wood_map():
    w,h=896,384
    v,u=np.mgrid[0:1:complex(h),0:1:complex(w)]
    vein=cloud((w,h),9)
    grain=np.sin(2*math.pi*(v*24+.22*vein+.3*np.sin(u*8)))
    fine=np.sin(2*math.pi*v*105+14*vein)
    rgb=np.array([103,69,44])+(13*grain+5*fine+18*vein+rng.normal(0,4,(h,w)))[:,:,None]*[1,.75,.48]
    Image.fromarray(np.uint8(np.clip(rgb,0,255))).save(out/'bois.jpg',quality=86)
wood_map()

buf=bytearray()
accessors,views,materials,images,textures,meshes,nodes=[],[],[],[],[],[],[]

def view(payload,target=None):
    index=len(views)
    layer=dict(buffer=0,byteOffset=len(buf),byteLength=len(payload))
    if target:
        layer['target']=target
    views.append(layer)
    buf.extend(payload)
    buf.extend(b'\0'*(-len(buf)%4))
    return index

def accessor(values,kind,dtype,ctype,target=None,bounds=False):
    arr=np.asarray(values,dtype=dtype)
    data=dict(bufferView=view(arr.tobytes(),target),componentType=ctype,count=len(arr),type=kind)
    if bounds:
        data.update(min=np.atleast_1d(arr.min(axis=0)).tolist(),max=np.atleast_1d(arr.max(axis=0)).tolist())
    accessors.append(data)
    return len(accessors)-1

def texture(name):
    img=(out/f'{name}.jpg').read_bytes()
    images.append(dict(bufferView=view(img),mimeType='image/jpeg',name=name))
    textures.append(dict(source=len(images)-1,sampler=0))
    return dict(index=len(textures)-1)

def matter(name,rgb,rough,tex=None,normal=None,metal=0.):
    data=dict(baseColorFactor=[*rgb,1.],roughnessFactor=rough,metallicFactor=metal)
    item=dict(name=name,pbrMetallicRoughness=data)
    if tex:
        data['baseColorTexture']=texture(tex)
    if normal:
        item['normalTexture']=dict(scale=.80,**texture(normal))
    materials.append(item)
    return len(materials)-1

veau=matter('Veau grené havane',(1.,1.,1.),.73,'veau','veau-normal')
mors=matter('Mors et angles ombrés',(.70,.60,.51),.76,'veau','veau-normal')
plein=matter('Papier vergé ivoire',(1.,1.,1.),.86,'tranche','tranche-normal')
dorure=matter('Or des fers usé',(.69,.40,.13),.40,metal=.70)
estompe=matter('Dorure dans les creux',(.39,.22,.07),.58,metal=.32)
fil_creme=matter('Lin écru',(.64,.46,.25),.91)
fil_ocre=matter('Soie ocre',(.37,.14,.062),.86)
chene=matter('Chêne ciré',(1.,1.,1.),.58,'bois')
pages=[matter(f'Page {i:02}',(1.,1.,1.),.87,f'page-{i:02}') for i in range(8)]

class Mesh:
    def __init__(self):
        self.p,self.uv,self.faces=[],[],[]
    def grid(self,coords,uv,reverse=False):
        ny,nx=coords.shape[:2]
        start=len(self.p)
        self.p.extend(coords.reshape(-1,3))
        self.uv.extend(uv.reshape(-1,2))
        for i in range(ny-1):
            for j in range(nx-1):
                a=start+i*nx+j;b=a+1;c=b+nx;d=a+nx
                self.faces.extend(((a,c,b),(a,d,c)) if reverse else ((a,b,c),(a,c,d)))
    def quad(self,p,uv=None,reverse=False):
        self.grid(np.array([[p[0],p[1]],[p[3],p[2]]],dtype=float),
                  np.array([[uv[0],uv[1]],[uv[3],uv[2]]] if uv is not None else [[[0,1],[1,1]],[[0,0],[1,0]]]),reverse)
    def box(self,x,y,z):
        x0,x1=x;y0,y1=y;z0,z1=z
        a,b,c,d=(x0,y0,z1),(x1,y0,z1),(x1,y1,z1),(x0,y1,z1)
        e,f,g,h=(x0,y0,z0),(x1,y0,z0),(x1,y1,z0),(x0,y1,z0)
        for q in [(a,b,c,d),(f,e,h,g),(e,f,b,a),(d,c,g,h),(e,a,d,h),(b,f,g,c)]:
            self.quad(q)
    def gltf(self,material):
        p=np.around(np.asarray(self.p,dtype='f4'),7)
        f=np.asarray(self.faces,dtype='u4')
        n=np.zeros_like(p)
        normals=np.cross(p[f[:,1]]-p[f[:,0]],p[f[:,2]]-p[f[:,0]])
        for i in range(3):
            np.add.at(n,f[:,i],normals)
        n/=np.maximum(1e-14,np.linalg.norm(n,axis=1))[:,None]
        dtype,ctype=('<u2',5123) if len(p)<=65535 else ('<u4',5125)
        return dict(attributes=dict(POSITION=accessor(p,'VEC3','<f4',5126,34962,True),
            NORMAL=accessor(np.around(n,4),'VEC3','<f4',5126,34962),
            TEXCOORD_0=accessor(np.around(self.uv,5),'VEC2','<f4',5126,34962)),
            indices=accessor(f.ravel(),'SCALAR',dtype,ctype,34963),
            material=material)

def node(name,parts):
    meshes.append(dict(name=name,primitives=[m.gltf(mat) for m,mat in parts]))
    nodes.append(dict(name=name,mesh=len(meshes)-1))
    return len(nodes)-1

def plate(sign):
    # A rounded perimeter maps the rectangular grid onto a gently worn board.
    v,u=np.mgrid[0:1:113j,0:1:85j]
    x0,x1=sorted((sign*.002,sign*.177))
    x=x0+(x1-x0)*u
    y=-.1215+.243*v
    radius=.0048
    cx=np.clip(x,x0+radius,x1-radius)
    cy=np.clip(y,-.1215+radius,.1215-radius)
    delta=np.maximum(radius,np.hypot(x-cx,y-cy))
    x=cx+(x-cx)*radius/delta
    y=cy+(y-cy)*radius/delta
    uv=np.stack((u,1-v),axis=-1)
    near=np.minimum(np.minimum(x-x0,x1-x),.1215-abs(y))
    # The two shallow impressed fillets catch light against the grain.
    tooling=.00030*np.exp(-((near-.0065)/.00058)**2)+.00025*np.exp(-((near-.0104)/.00058)**2)
    grain=(
        .000055*np.sin(x*631)*np.cos(y*610)+
        .000046*np.sin((x+.68*y)*1260)+
        .000035*np.cos(x*2477-y*2018))
    warp=.00039*np.sin(v*4.1)*np.sin(u*3.2)
    bevel=.00115*(1.-np.clip(near/.0026,0.,1.))**1.45
    zFront=-.019+warp+grain*.32-bevel
    zBack=-.0255+warp+bevel-grain+tooling
    mesh=Mesh()
    nearface=np.stack((x,y,zFront),axis=-1)
    farface=np.stack((x,y,zBack),axis=-1)
    mesh.grid(nearface,uv)
    mesh.grid(farface,uv,True)
    # The same edge samples close both skins. Extra layers round the edge.
    rim=Mesh()
    for span in [(0,slice(None)),(slice(None),-1),(-1,slice(None)),(slice(None),0)]:
        a=nearface[span];b=farface[span]
        rev=span[0]==-1 or span[1]==0
        if rev:
            a=a[::-1];b=b[::-1]
        rows=[]
        for i in range(5):
            t=i/4
            row=(1-t)*a+t*b
            outward=np.array([0,-1,0] if span[0]==0 else [0,1,0] if span[0]==-1 else [1,0,0] if span[1]==-1 else [-1,0,0])
            row+=.0006*math.sin(t*math.pi)*outward
            rows.append(row)
        vp,up=np.mgrid[0:1:5j,0:1:complex(len(a))]
        rim.grid(np.array(rows),np.stack((up,vp),axis=-1),True)
    return [(mesh,veau),(rim,mors)]

def stack(sign):
    paper=Mesh()
    # The edges of 171 physical leaves are distributed across both blocks.
    count=171
    t=np.linspace(0,1,75)
    outside=sign*.1708
    for page in range(count):
        h=-.019+.019*page/count
        wobble=.00030*np.sin(t*8+page*.18)+.00016*np.cos(t*29-page*.31)
        skew=.00035*np.sin(page*.63)
        side=np.stack((outside+sign*(wobble+skew),-.1176+.2352*t,np.full_like(t,h)),axis=-1)
        nextside=side.copy()
        nextside[:,0]-=sign*.00008
        nextside[:,2]+=.019/count*.80
        uv=np.stack((t,np.full_like(t,page/count)),axis=-1)
        paper.grid(np.array([side,nextside]),np.array([uv,uv+(.0,.004)]),reverse=sign<0)
        for tip in (-1,1):
            x=sign*(.004+.1664*t)
            y=tip*(.1176+.0004*np.sin(t*7+page*.23))
            strip=np.stack((x,y,np.full_like(t,h)),axis=-1)
            cap=strip.copy()
            cap[:,1]-=tip*.00012
            cap[:,2]+=.019/count*.80
            paper.grid(np.array([strip,cap]),np.array([uv,uv+(.0,.004)]),reverse=sign*tip>0)
    return paper

def ruling(mesh,curve,r=.00032):
    # Thin closed tubes preserve the rounded impression under grazing light.
    points=np.array(curve)
    gradients=np.gradient(points,axis=0)
    dirs=gradients/np.linalg.norm(gradients,axis=1)[:,None]
    other=np.cross(dirs,np.array([0.,0.,1.]))
    other/=np.linalg.norm(other,axis=1)[:,None]
    v,s=np.mgrid[0:1:complex(len(points)),0:1:9j]
    coords=points[:,None,:]+r*np.cos(s*2*np.pi)[:,:,None]*other[:,None,:]+np.stack(
        (np.zeros_like(s),np.zeros_like(s),r*np.sin(s*2*np.pi)),axis=-1)
    mesh.grid(coords,np.stack((s,v),axis=-1))

binding_dates=(-.081,-.041,0.,.041,.081)
def spine_point(t,y,extra=0.):
    ridge=sum(.00215*np.exp(-((y-k)/.0027)**2) for k in binding_dates)
    crinkle=.00037*np.sin(t*7.4+y*94)*np.sin(y*137-t*3)
    return np.array([(.019+ridge+crinkle+extra)*np.cos(t),y,
                     (-.009-ridge*.57-crinkle-extra)*np.sin(t)])

def backstrip():
    spine=Mesh()
    v,u=np.mgrid[0:1:183j,0:1:65j]
    points=spine_point(np.pi*u,-.1215+.243*v).transpose((1,2,0))
    spine.grid(points,np.stack((u,1-v),axis=-1))
    dies=[Mesh(),Mesh()]
    for tip in (-1,1):
        y=tip*.1215
        for a,b in zip(np.linspace(0.,np.pi,65)[:-1],np.linspace(0.,np.pi,65)[1:]):
            center=(0.,y,-.0001)
            pts=[spine_point(a,y),spine_point(b,y),center]
            start=len(spine.p)
            spine.p.extend(pts)
            spine.uv.extend([(a/np.pi,.5),(b/np.pi,.5),(.5,1.)])
            spine.faces.append((start,start+1,start+2) if tip<0 else (start,start+2,start+1))
    # Double gilt rules and small fleurons stamped between the raised cords.
    for y in binding_dates:
        for dy in (-.0033,.0033):
            ruling(dies[int(y>.05)],[spine_point(t,y+dy,.00024) for t in np.linspace(.17,2.97,47)],.000125)
    for a,b in zip((-.117,*binding_dates),(*binding_dates,.117)):
        for t in (.32,2.82):
            ruling(dies[1],[spine_point(t,y,.00022) for y in np.linspace(a+.0037,b-.0037,36)],.000105)
    for i,y in enumerate((-.103,-.061,-.0205,.0205,.061,.103)):
        for k in range(8):
            a=k*np.pi/4
            curve=[]
            for tt in np.linspace(0,2*np.pi,33):
                r=.0039*np.sin(tt/2)
                x=r*np.cos(a)+.00142*np.sin(tt)*np.cos(a+np.pi/2)
                yy=r*np.sin(a)+.00142*np.sin(tt)*np.sin(a+np.pi/2)
                curve.append(spine_point(np.pi/2+x/.018,y+yy,.00041))
            ruling(dies[(i+k)%3==0],curve,.000145)
        for t in (.68,2.46):
            for side in (-1,1):
                curve=[spine_point(t+side*.16*np.sin(p),y+.0028*np.cos(p),.00025) for p in np.linspace(0,2*np.pi,25)]
                ruling(dies[i%2],curve,.00012)
    for side in (-1,1):
        for layer in (0,1):
            y=side*(.1170+layer*.0017)
            for j in range(36):
                a=(j+.1)*np.pi/36
                curve=[spine_point(t,y+.00037*math.sin(t*19),.00073) for t in np.linspace(a,a+.074,10)]
                ruling(dies[1],curve,.00017 if j%2 else .00021)
    return [(spine,veau),(dies[0],dorure),(dies[1],estompe)]

book_root=len(nodes)
nodes.append(dict(name='Fables — Paris 1668',children=[],translation=[.079,.038,0],
                  rotation=[-math.sqrt(.5),0,0,math.sqrt(.5)]))
def child(name,parts):
    i=node(name,parts)
    nodes[book_root]['children'].append(i)
    return i

articulation={}
for side,sign in [('gauche',-1),('droite',1)]:
    board=child('plat_'+side,plate(sign))
    block=child('bloc_'+side,[(stack(sign),plein)])
    paper=Mesh()
    a,b=sorted((sign*.171,0))
    paper.quad([(a,-.1178,0),(b,-.1178,0),(b,.1178,0),(a,.1178,0)])
    sheet=child('papier_'+side,[(paper,pages[0 if sign<0 else 1])])
    if sign>0:
        articulation={board:0.,block:.0024,sheet:.0025}
    else:
        nodes[block].update(translation=[0,0,-.0119],scale=[1,1,.38])
        nodes[sheet]['translation']=[0,0,-.01175]
spine=child('dos_souple',backstrip())
nodes[spine].update(rotation=[0.,-math.sqrt(.5),0.,math.sqrt(.5)],translation=[0.,0.,-.010],scale=[.87,1.,1.])

proxy=Mesh()
proxy.box((-.177,0.),(-.1215,.1215),(-.0255,-.019))
proxy.box((-.177,0.),(-.1215,.1215),(.000,.0065))
leaves=Mesh()
leaves.box((-.1705,-.008),(-.1176,.1176),(-.0187,-.0003))
nodes[child('silhouette_fermee',[(proxy,veau),(leaves,plein)])]['scale']=[.001,.001,.001]

for i in range(20):
    w=.171/20
    for face in ('recto','verso'):
        paper=Mesh()
        z=.00006 if face=='recto' else -.00006
        p=[(0,-.1178,z),(w,-.1178,z),(w,.1178,z),(0,.1178,z)]
        uv=[(i/20,1),((i+1)/20,1),((i+1)/20,0),(i/20,0)]
        if face=='verso':
            uv=[(1-u,v) for u,v in uv]
        paper.quad(p,uv,face=='verso')
        n=child(f'{face}_{i:02}',[(paper,pages[1 if face=='recto' else 2])])
        nodes[n]['scale']=[.001,.001,.001]

table=Mesh()
table.box((-.25,.25),(-.021,.012),(-.17,.17))
table.box((-.217,.217),(-.078,-.021),(-.133,.133))
for x in (-.195,.195):
    for z in (-.111,.111):
        table.box((x-.024,x+.024),(-1.,-.022),(z-.023,z+.023))
table.box((-.191,.191),(-.74,-.69),(-.027,.027))
for x in (-.193,.193):
    table.box((x-.022,x+.022),(-.748,-.681),(-.111,.111))
stand=node('pupitre',[(table,chene)])

# The same GLB opens visibly in Blender and provides the bind meshes in OASIS.
# The animation is a preview. In-game, the grip gives the exact opening angle.
channels,samplers=[],[]
times=accessor([0.,.22,.95,1.65,2.5],'SCALAR','<f4',5126,bounds=True)
angles=[np.pi,np.pi,.28,0.,0.]
for n,h in articulation.items():
    endZ= -.0025 if n==sheet else 0.
    nodes[n].update(rotation=[0.,-1.,0.,0.],translation=[0.,0.,-.019])
    for path,values,kind in (
        ('rotation',[(0.,-math.sin(a/2),0.,math.cos(a/2)) for a in angles],'VEC4'),
        ('translation',[(0.,0.,-.019*(a/np.pi)+endZ*(1-a/np.pi)) for a in angles],'VEC3')):
        idx=accessor(values,kind,'<f4',5126)
        channels.append(dict(sampler=len(samplers),target=dict(node=n,path=path)))
        samplers.append(dict(input=times,output=idx,interpolation='LINEAR'))
for path,values,kind in (
    ('rotation',[(0.,-math.sin(a/4),0.,math.cos(a/4)) for a in angles],'VEC4'),
    ('translation',[(0.,0.,-(.010+.007*(1-a/np.pi))) for a in angles],'VEC3'),
    ('scale',[(.87+.13*(1-a/np.pi),1.,1.-.25*(1-a/np.pi)) for a in angles],'VEC3')):
    idx=accessor(values,kind,'<f4',5126)
    channels.append(dict(sampler=len(samplers),target=dict(node=spine,path=path)))
    samplers.append(dict(input=times,output=idx,interpolation='LINEAR'))
doc=dict(asset=dict(version='2.0',generator='OASIS — Reliure, 1668'),
    scenes=[dict(name='Les Fables sur leur table',nodes=[stand,book_root])],scene=0,nodes=nodes,meshes=meshes,
    accessors=accessors,bufferViews=views,materials=materials,images=images,textures=textures,
    buffers=[dict(byteLength=len(buf))],
    samplers=[dict(minFilter=9987,magFilter=9729,wrapS=33071,wrapT=33071)],
    animations=[dict(name='Ouvrir le volume',samplers=samplers,channels=channels)])
js=json.dumps(doc,separators=(',',':'),ensure_ascii=False).encode('utf-8')
js+=b' '*(-len(js)%4)
header=struct.pack('<4sIII4s',b'glTF',2,28+len(js)+len(buf),len(js),b'JSON')
(out/'Fables-1668.glb').write_bytes(header+js+struct.pack('<I4s',len(buf),b'BIN\0')+buf)
for m in meshes:
    triangles=sum(accessors[v['indices']]['count']//3 for v in m['primitives'])
    if not (m['name'].startswith('recto_') or m['name'].startswith('verso_')):
        print(f"{m['name']}: {triangles:,}")
print("Book:", sum(accessors[v['indices']]['count']//3 for m in meshes if m['name'] not in ('pupitre','silhouette_fermee') for v in m['primitives']))
