"""Build the original meshes and printable surfaces for the 1668 book."""
import argparse
from pathlib import Path
import json
import math
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageOps, ImageFilter

cli = argparse.ArgumentParser()
cli.add_argument('reference', type=Path)
cli.add_argument('font', type=Path)
args = cli.parse_args()
out = Path(__file__).parent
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
for i,block in enumerate((out/'Fables.txt').read_text(encoding='utf-8').strip().split('\n\n')):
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
    Image.fromarray(np.uint8(np.clip(rgb,0,255))).save(out/f'{name}.jpg',quality=91,optimize=True)
    gy,gx=np.gradient(relief)
    normal=np.stack((-gx*strength,gy*strength,np.ones((h,w))),axis=-1)
    normal/=np.linalg.norm(normal,axis=-1)[:,:,None]
    Image.fromarray(np.uint8(np.clip((normal+1)*127.5,0,255))).save(out/f'{name}-normal.jpg',quality=90,subsampling=0,optimize=True)

detail('veau',(116,69,40),(768,1024),'leather',.73)
detail('tranche',(200,174,122),(512,384),'paper',.48)

data=bytearray()
views,accessors,meshes,nodes,materials,images,textures=[],[],[],[],[],[],[]
def accessor(values,dtype,shape,components,target):
    a=np.asarray(values,dtype=dtype)
    views.append(dict(buffer=0,byteOffset=len(data),byteLength=a.nbytes,target=target))
    data.extend(a.tobytes())
    data.extend(b'\0'*(-len(data)%4))
    d=dict(bufferView=len(views)-1,componentType=components,count=len(a),type=shape)
    if shape=='VEC3' and target==34962:
        d.update(min=a.min(0).tolist(),max=a.max(0).tolist())
    accessors.append(d)
    return len(accessors)-1

def texture(name):
    images.append({'uri':name+'.jpg'})
    textures.append(dict(source=len(images)-1,sampler=0))
    return dict(index=len(textures)-1)

def material(name,color,rough,tex=None,normal=None,metal=0):
    mat=dict(name=name,pbrMetallicRoughness=dict(baseColorFactor=[*color,1],roughnessFactor=rough,metallicFactor=metal))
    if tex:mat['pbrMetallicRoughness']['baseColorTexture']=texture(tex)
    if normal:mat['normalTexture']=dict(scale=.8,**texture(normal))
    materials.append(mat)
    return len(materials)-1

leather=material('Veau havane',(1,1,1),.64,'veau','veau-normal')
edge=material('Tranche de papier',(1,1,1),.89,'tranche','tranche-normal')
oak=material('Bois du pupitre',(.105,.057,.032),.82)
pages=[material(f'Page {i:02}',(1,1,1),.88,f'page-{i:02}') for i in range(8)]

class Shape:
    def __init__(self):
        self.p,self.uv,self.n,self.i=[],[],[],[]
    def face(self,points,uvs=None):
        a,b,c=np.array(points[:3])
        n=np.cross(b-a,c-a)
        n=(n/np.linalg.norm(n)).tolist()
        start=len(self.p)
        self.p.extend(points)
        self.n.extend([n]*len(points))
        self.uv.extend(uvs or [(p[0]/.18,p[1]/.243+.5) for p in points])
        for i in range(1,len(points)-1):self.i.extend([start,start+i,start+i+1])
    def box(self,x,y,z):
        lo,hi=x; bottom,top=y; back,front=z
        a,b,c,d=(lo,bottom,front),(hi,bottom,front),(hi,top,front),(lo,top,front)
        A,B,C,D=(lo,bottom,back),(hi,bottom,back),(hi,top,back),(lo,top,back)
        for points in [(a,b,c,d),(B,A,D,C),(a,A,B,b),(d,c,C,D),(A,a,d,D),(b,B,C,c)]:
            self.face(points,[(0,1),(1,1),(1,0),(0,0)])
    def plate(self,x0,x1,y0,y1,z0,z1,r):
        rings=[]
        for z,inset in [(z0,.0012),(z0+.0012,0),(z1-.0012,0),(z1,.0012)]:
            points=[]
            for cx,cy,angle in [(x1-r,y0+r,-math.pi/2),(x1-r,y1-r,0),(x0+r,y1-r,math.pi/2),(x0+r,y0+r,math.pi)]:
                for i in range(8):
                    t=angle+i*math.pi/14
                    points.append((cx+(r-inset)*math.cos(t),cy+(r-inset)*math.sin(t),z))
            rings.append(points)
        for rim in (rings[-1],rings[0][::-1]):
            self.face(rim,[((x-x0)/(x1-x0),(y1-y)/(y1-y0)) for x,y,_ in rim])
        for a,b in zip(rings,rings[1:]):
            for i in range(len(a)):
                j=(i+1)%len(a)
                self.face([a[i],a[j],b[j],b[i]],[(i/32,0),(j/32,0),(j/32,.1),(i/32,.1)])
    def publish(self,name,mat):
        pos=accessor(self.p,'<f4','VEC3',5126,34962)
        normal=accessor(self.n,'<f4','VEC3',5126,34962)
        uv=accessor(self.uv,'<f4','VEC2',5126,34962)
        indices=accessor(self.i,'<u2','SCALAR',5123,34963)
        meshes.append(dict(primitives=[dict(attributes=dict(POSITION=pos,NORMAL=normal,TEXCOORD_0=uv),indices=indices,material=mat)]))
        nodes.append(dict(name=name,mesh=len(meshes)-1))

for side,sign in [('gauche',-1),('droite',1)]:
    p=Shape()
    p.plate(*sorted((sign*.002,sign*.177)),-.1215,.1215,-.026,-.019,.004)
    p.publish(f'plat_{side}',leather)
    p=Shape()
    p.plate(*sorted((sign*.004,sign*.1705)),-.118,.118,-.019,0,.002)
    p.publish(f'bloc_{side}',edge)
    p=Shape()
    x=sorted((0,sign*.171))
    p.face([(x[0],-.118,0),(x[1],-.118,0),(x[1],.118,0),(x[0],.118,0)],[(0,1),(1,1),(1,0),(0,0)])
    p.publish(f'papier_{side}',pages[0])

p=Shape()
ys=sorted({-.1215,.1215,*[v for y in (-.088,-.051,-.013,.025,.063,.100) for v in (y-.0035,y-.002,y+.002,y+.0035)]})
for y0,y1 in zip(ys,ys[1:]):
    def point(y,t):
        ridge=.0019*max(0,1-min(abs(y-v) for v in (-.088,-.051,-.013,.025,.063,.100))/.0037)
        return ((.020+ridge)*math.cos(t),y,(-.007-ridge)*math.sin(t))
    for k in range(32):
        a=math.pi*k/32;b=math.pi*(k+1)/32
        p.face([point(y0,b),point(y0,a),point(y1,a),point(y1,b)],[(k/32,y0/.243+.5),((k+1)/32,y0/.243+.5),((k+1)/32,y1/.243+.5),(k/32,y1/.243+.5)])
p.publish('dos_souple',leather)

for i in range(20):
    w=.171/20
    for face in ('recto','verso'):
        shape=Shape()
        corners=[(0,-.118,.00006),(w,-.118,.00006),(w,.118,.00006),(0,.118,.00006)]
        uv=[(i/20,1),((i+1)/20,1),((i+1)/20,0),(i/20,0)]
        if face=='verso':
            corners=[(x,y,-z) for x,y,z in corners][::-1]
            uv=[(1-u,v) for u,v in uv][::-1]
        shape.face(corners,uv)
        shape.publish(f'{face}_{i:02}',pages[0])

p=Shape()
p.box((-.20,.20),(-.012,.012),(-.13,.13))
for x in (-.146,.146):
    p.box((x-.026,x+.026),(-1.,-.012),(-.083,.083))
p.publish('pupitre',oak)

(out/'volume.bin').write_bytes(data)
doc=dict(asset=dict(version='2.0',generator='OASIS PATCH-021'),scenes=[dict(nodes=list(range(len(nodes))))],scene=0,
         nodes=nodes,meshes=meshes,materials=materials,accessors=accessors,bufferViews=views,
         images=images,textures=textures,samplers=[dict(magFilter=9729,minFilter=9987,wrapS=33071,wrapT=33071)],
         buffers=[dict(uri='volume.bin',byteLength=len(data))])
# Include the eight page slots in cgltf even when only used by the live rig.
(out/'volume.gltf').write_text(json.dumps(doc,separators=(',',':')),encoding='utf-8')
