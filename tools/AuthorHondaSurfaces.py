#!/usr/bin/env python3
"""Offline GLB material authoring for the two Honda rigs.
Preserve geometry, node/mesh/material identities, animations and rig metadata.
Only UV seam vertices are duplicated. Textures are embedded, not runtime noise.
No third-party Python dependencies, network, Blender or GPU work per frame.
"""
import argparse
from array import array
import json
import math
from pathlib import Path
import random
import struct
import zlib

# Each slot is explicitly matched to the original asset. No generic vehicle
# recolour, no change to lamp alpha, light emission, gauge geometry or controls.
BIKE = [
    'tyre','rubber','abs','vinyl','cast','cast','brushed','zinc',
    'oily','steel','polished','blacksteel','brushed','hot','enamel',
    'void','paint','blacksteel','poly','brass','glass','indicator','filament',
    'vinyl','reflector','filament','enamel','chrome','ceramic','indicator',
    'filament','indicator','filament','filament','dial','glass','ink',
    'dial','ink','filament','ink','filament','tread','filament','filament',
    'headlamp','filament','poly','mirror','tail','filament',
]
BIGRED = [
    'cast','abs','zinc','brushed','chrome','rubber','abs','brass','glass',
    'filament','filament','reflector','blacksteel','headlamp','blacksteel',
    'filament','filament','poly','cast','tail','vinyl','vinyl','tread',
    'tyre','filament','filament','void','indicator','indicator','paint',
    'brass','hot','blacksteel','ceramic',
]
# tile size (m), fine height (m), grain cells per tile, colour modulation,
# roughness variation. Material colour, roughness and metal factors remain
# authored per slot. Transparent/emissive components have their own recipes.
RECIPES = {
    'tyre': (.12,.000085,80,22,30),
    'tread': (.12,.00014,60,30,35),
    'rubber': (.08,.00006,64,18,23),
    'abs': (.08,.000045,80,16,25),
    'vinyl': (.10,.00018,72,24,28),
    'cast': (.12,.00012,88,28,35),
    'brushed': (.10,.000035,96,15,24),
    'zinc': (.10,.000045,64,23,28),
    'oily': (.10,.00005,56,35,48),
    'steel': (.10,.000035,72,19,27),
    'polished': (.10,.000012,96,10,16),
    'blacksteel': (.10,.00005,64,19,25),
    'hot': (.16,.000045,48,28,35),
    'enamel': (.16,.000035,56,12,20),
    'paint': (.18,.000021,64,8,14),
    'poly': (.16,.000045,64,13,20),
    'brass': (.10,.000035,56,18,25),
    'glass': (.12,.000006,48,3,7),
    'indicator': (.035,.00008,14,9,18),
    'filament': (.025,.000003,32,3,8),
    'void': (.10,.00002,48,10,10),
    'reflector': (.12,.000008,48,3,7),
    'chrome': (.10,.000007,96,4,10),
    'ceramic': (.08,.000025,64,9,15),
    'dial': (.09,.000025,96,13,18),
    'ink': (.09,.000012,64,6,12),
    'headlamp': (.16,.00036,16,7,12),
    'mirror': (.12,.000004,48,2,6),
    'tail': (.10,.00022,12,10,20),
}

def parse_glb(raw):
    if struct.unpack_from('<III', raw) != (0x46546c67, 2, len(raw)):
        raise ValueError('Expected GLB 2.0')
    size, kind = struct.unpack_from('<II', raw, 12)
    if kind != 0x4e4f534a:
        raise ValueError('Missing JSON')
    end = 20 + size
    count, kind = struct.unpack_from('<II', raw, end)
    if kind != 0x004e4942 or end + 8 + count != len(raw):
        raise ValueError('Expected one embedded BIN')
    return json.loads(raw[20:end]), bytearray(raw[end+8:])

def pack_glb(doc, binary):
    doc['buffers'][0]['byteLength'] = len(binary)
    j = json.dumps(doc, ensure_ascii=False, separators=(',', ':')).encode('utf-8')
    j += b' ' * (-len(j) % 4)
    binary += b'\0' * (-len(binary) % 4)
    return (struct.pack('<IIIII', 0x46546c67, 2, 28+len(j)+len(binary),
                        len(j), 0x4e4f534a) + j +
            struct.pack('<II', len(binary), 0x004e4942) + binary)

def add_view(doc, binary, data, target=None):
    binary.extend(b'\0' * (-len(binary) % 4))
    view = {'buffer': 0, 'byteOffset': len(binary), 'byteLength': len(data)}
    if target is not None:
        view['target'] = target
    binary.extend(data)
    doc['bufferViews'].append(view)
    return len(doc['bufferViews'])-1

COMPONENT = {5120: 'b', 5121: 'B', 5122: 'h', 5123: 'H', 5125: 'I', 5126: 'f'}
WIDTH = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}
def rows(doc, binary, index):
    a = doc['accessors'][index]
    if 'sparse' in a:
        raise ValueError('Sparse vertex accessor requires explicit authoring')
    v = doc['bufferViews'][a['bufferView']]
    fmt = struct.Struct('<' + COMPONENT[a['componentType']] * WIDTH[a['type']])
    offset = v.get('byteOffset',0) + a.get('byteOffset',0)
    stride = v.get('byteStride',fmt.size)
    return a, fmt, [fmt.unpack_from(binary, offset+i*stride) for i in range(a['count'])]

def accessor(doc, binary, template, fmt, values, target):
    a = dict(template)
    a.pop('byteOffset',None)
    a.pop('min',None)
    a.pop('max',None)
    a['count'] = len(values)
    a['bufferView'] = add_view(doc,binary,b''.join(fmt.pack(*v) for v in values),target)
    if template.get('min') is not None or template.get('max') is not None:
        a['min'] = [min(v) for v in zip(*values)]
        a['max'] = [max(v) for v in zip(*values)]
    doc['accessors'].append(a)
    return len(doc['accessors'])-1

def chart(a,b,c):
    x,y,z = (b[i]-a[i] for i in range(3))
    u,v,w = (c[i]-a[i] for i in range(3))
    n = (y*w-z*v,z*u-x*w,x*v-y*u)
    k = max(range(3),key=lambda i:abs(n[i]))
    return k, n[k] >= 0

def uv_for(p, key, tile):
    k, positive = key
    # Orient each chart consistently with its face normal, including opposite
    # faces. UV is in local metric space and follows each moving rig part.
    u,v = ((p[1],p[2]),(p[2],p[0]),(p[0],p[1]))[k]
    return ((u if positive else -u)/tile, v/tile)

def unwrap(doc,binary,prim,tile):
    attrs = prim['attributes']
    if 'TEXCOORD_0' in attrs:
        return
    if prim.get('mode',4) != 4 or 'POSITION' not in attrs:
        raise ValueError('Expected indexed triangle surface')
    _,_,pos = rows(doc,binary,attrs['POSITION'])
    if 'indices' in prim:
        _,_,ii = rows(doc,binary,prim['indices'])
        indices = [i[0] for i in ii]
    else:
        indices = list(range(len(pos)))
    if len(indices)%3 or any(i<0 or i>=len(pos) for i in indices):
        raise ValueError('Invalid triangle indices')
    remap, old, uv, new = {}, [], [], []
    for t in range(0,len(indices),3):
        tri = indices[t:t+3]
        axis = chart(*(pos[i] for i in tri))
        for i in tri:
            key = (i,axis)
            if key not in remap:
                remap[key] = len(old)
                old.append(i)
                uv.append(uv_for(pos[i],axis,tile))
            new.append((remap[key],))
    # Copy every per-vertex attribute and morph delta across chart seams.
    # No position, normal, triangle, node or animation is discarded.
    def copy_attrs(group):
        for key, ix in list(group.items()):
            a,fmt,data = rows(doc,binary,ix)
            if len(data)!=len(pos):
                raise ValueError('Vertex attribute count mismatch')
            group[key] = accessor(doc,binary,a,fmt,[data[i] for i in old],34962)
    copy_attrs(attrs)
    for target in prim.get('targets',[]):
        copy_attrs(target)
    attrs['TEXCOORD_0'] = accessor(doc,binary,
        {'componentType':5126,'type':'VEC2'},struct.Struct('<ff'),uv,34962)
    # Tangents, if ever introduced, must be rebuilt for new UV charts.
    attrs.pop('TANGENT',None)
    prim['indices'] = accessor(doc,binary,
        {'componentType':5125,'type':'SCALAR'},struct.Struct('<I'),new,34963)
    if len(new)!=len(indices) or any(old[v[0]]!=i for v,i in zip(new,indices)):
        raise ValueError('UV authoring changed triangle topology')

def png(n, rgb):
    def chunk(tag, b):
        return struct.pack('>I',len(b))+tag+b+struct.pack('>I',zlib.crc32(tag+b)&0xffffffff)
    stride=3*n
    # Sub filter is deterministic and substantially reduces smooth normal maps.
    filtered=bytearray()
    for y in range(n):
        line=rgb[y*stride:(y+1)*stride]
        filtered.append(1)
        filtered.extend(line[:3])
        filtered.extend((line[i]-line[i-3])&255 for i in range(3,stride))
    return (b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',n,n,8,2,0,0,0))+
            chunk(b'IDAT',zlib.compress(filtered,6))+chunk(b'IEND',b''))

def grid(n,gx,gy,rng):
    """Seamless smooth random height, not per-pixel white noise."""
    values=[rng.random() for _ in range(gx*gy)]
    def axis(count):
        result=[]
        for i in range(n):
            x=i*count/n
            a=int(x)
            f=x-a
            result.append((a,(a+1)%count,f*f*(3-2*f)))
        return result
    xx,yy=axis(gx),axis(gy)
    out=array('f')
    for y,y1,v in yy:
        for x,x1,u in xx:
            a=values[y*gx+x]; b=values[y*gx+x1]
            c=values[y1*gx+x]; d=values[y1*gx+x1]
            out.append((a+(b-a)*u)*(1-v)+(c+(d-c)*u)*v)
    return out

def byte(x):
    return max(0,min(255,int(x+.5)))

def maps(family,n):
    tile,depth,cells,color,rough=RECIPES[family]
    rng=random.Random('OASIS vehicle material 1 '+family)
    anisotropic=family in ('brushed','polished','chrome','steel','oily')
    grain=grid(n,cells,max(4,cells//12) if anisotropic else cells,rng)
    broad=grid(n,9,9,rng)
    fine=grid(n,min(n//2,cells*3),min(n//2,cells*3),rng)
    h=array('f')
    for i,(a,b,c) in enumerate(zip(grain,broad,fine)):
        x,y=i%n,i//n
        if family=='headlamp':
            # Vertical flutes plus horizontal cross-prisms in pressed glass.
            flute=.5+.5*math.cos(2*math.pi*14*x/n)
            prism=.5+.5*math.cos(2*math.pi*6*y/n)
            value=.75*flute+.20*prism+.05*c
        elif family in ('tail','indicator'):
            # Small crossed lenticular ridges on coloured molded acrylic.
            u=.5+.5*math.cos(2*math.pi*12*x/n)
            v=.5+.5*math.cos(2*math.pi*12*y/n)
            value=.48*u+.48*v+.04*c
        elif family=='vinyl':
            # Rounded embossed pebble grain with shallow valleys.
            value=.70*math.sqrt(a)+.18*b+.12*c
        else:
            value=.68*a+.22*b+.10*c
        h.append(value)
    base,normal,orm=bytearray(),bytearray(),bytearray()
    step=tile/n
    for y in range(n):
        row=y*n
        above=((y-1)%n)*n; below=((y+1)%n)*n
        for x in range(n):
            i=row+x
            # Height-derived tangent-space normal (glTF +Y).
            dx=(h[row+(x+1)%n]-h[row+(x-1)%n])*depth/(2*step)
            dy=(h[below+x]-h[above+x])*depth/(2*step)
            length=math.sqrt(1+dx*dx+dy*dy)
            normal.extend((byte(127.5*(1-dx/length)),
                           byte(127.5*(1+dy/length)),byte(127.5*(1+1/length))))
            g=byte(255-color*(.65*(1-broad[i])+.35*(1-h[i])))
            base.extend((g,g,g))
            # glTF factors remain authoritative. G modulates roughness,
            # B=1 preserves the authored metallic factor; no fake AO.
            r=byte(255-rough*(.5*grain[i]+.5*broad[i]))
            orm.extend((255,r,255))
    return [png(n,x) for x in (base,normal,orm)]

def image_texture(doc,binary,name,data,sampler):
    images=doc.setdefault('images',[])
    textures=doc.setdefault('textures',[])
    images.append({'name':name,'mimeType':'image/png',
                   'bufferView':add_view(doc,binary,data)})
    textures.append({'name':name,'source':len(images)-1,'sampler':sampler})
    return len(textures)-1

def author(path, resolution=1024):
    doc,binary=parse_glb(path.read_bytes())
    families=BIKE if path.name=='xl500r-1982.glb' else BIGRED if path.name=='atc250es-1985.glb' else None
    if families is None or len(doc['materials'])!=len(families):
        raise ValueError('Unexpected vehicle material catalogue: '+path.name)
    if doc.get('extras',{}).get('oasis_vehicle_surface_v1'):
        raise ValueError('Expected unmodified source GLB')
    # All slots currently lack maps. Fail on a changed source rather than
    # silently overwrite a new artist-authored texture.
    for material in doc['materials']:
        pbr=material.get('pbrMetallicRoughness',{})
        if 'baseColorTexture' in pbr or 'metallicRoughnessTexture' in pbr or 'normalTexture' in material:
            raise ValueError('Source material already textured: '+material.get('name',''))
    samplers=doc.setdefault('samplers',[])
    sampler=len(samplers)
    samplers.append({'magFilter':9729,'minFilter':9987,'wrapS':10497,'wrapT':10497})
    shared={}
    for i,family in enumerate(families):
        if family not in shared:
            shared[family]=[image_texture(doc,binary,family+'_'+role,png_bytes,sampler)
                            for role,png_bytes in zip(('base','normal','orm'),maps(family,resolution))]
        base,normal,orm=shared[family]
        m=doc['materials'][i]
        pbr=m.setdefault('pbrMetallicRoughness',{})
        pbr['baseColorTexture']={'index':base}
        pbr['metallicRoughnessTexture']={'index':orm}
        m['normalTexture']={'index':normal,'scale':1.0}
    count=0
    for mesh in doc['meshes']:
        for prim in mesh['primitives']:
            if 'material' not in prim:
                raise ValueError('Unclassified vehicle primitive')
            family=families[prim['material']]
            unwrap(doc,binary,prim,RECIPES[family][0])
            count+=1
    for mesh in doc['meshes']:
        for prim in mesh['primitives']:
            attrs=prim['attributes']
            assert doc['accessors'][attrs['TEXCOORD_0']]['count']==doc['accessors'][attrs['POSITION']]['count']
    doc.setdefault('extras',{})['oasis_vehicle_surface_v1']={
        'resolution':resolution,'primitive_count':count,'material_count':len(families),
        'method':'offline material-specific authored PBR, metric box charts'}
    result=pack_glb(doc,binary)
    verified,_=parse_glb(result)
    assert len(verified['nodes'])==len(doc['nodes'])
    temp=path.with_suffix('.glb.tmp')
    temp.write_bytes(result)
    temp.replace(path)
    print(f'[OASIS] {path.name}: {count} textured primitives, {len(families)} materials, {len(shared)} PBR families, {resolution}px')

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('model',type=Path)
    parser.add_argument('--resolution',type=int,default=1024,choices=(32,1024,2048))
    args=parser.parse_args()
    author(args.model,args.resolution)
