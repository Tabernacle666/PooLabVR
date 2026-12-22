"""Vérifie les binaires reconstruits, y compris les pistes de la retenue du capot."""
from pathlib import Path
import array
import hashlib
import json
import math
import struct
import sys

base=Path(__file__).resolve().parent
src=Path(sys.argv[1])
catalog=json.loads((base/'archive.json').read_bytes())
bindings=json.loads((base.parents[1]/'assets/materials/bindings.json').read_bytes())['sources']
for file,digest in catalog['files'].items():
    assert hashlib.sha256((src/file).read_bytes()).hexdigest()==digest,file

def verify(name,variant):
    rig=json.loads((src/(name+'-rig.json')).read_bytes())
    raw=(src/(name+'.glb')).read_bytes()
    magic,v,size,jl,typ=struct.unpack_from('<4sIII4s',raw)
    assert (magic,v,size,typ)==(b'glTF',2,len(raw),b'JSON')
    doc=json.loads(raw[20:20+jl])
    assert struct.unpack_from('<I4s',raw,20+jl)==(len(raw)-28-jl,b'BIN\0')
    assert doc['buffers']==[{'byteLength':len(raw)-28-jl}]
    buf=memoryview(raw)[28+jl:]
    def read(i):
        acc=doc['accessors'][i]
        view=doc['bufferViews'][acc['bufferView']]
        start=view['byteOffset'];end=start+view['byteLength']
        assert start%4==0 and end<=len(buf)
        vals=array.array({5126:'f',5123:'H',5125:'I'}[acc['componentType']])
        vals.frombytes(buf[start:end])
        if sys.byteorder=='big':vals.byteswap()
        assert len(vals)==acc['count']*{'SCALAR':1,'VEC3':3,'VEC4':4}[acc['type']]
        return vals
    nodes=doc['nodes'];root=doc['scenes'][0]['nodes'][0]
    assert nodes[root]['name']==rig['root'] and len(nodes)<=8192
    ids={n['name']:i for i,n in enumerate(nodes)}
    assert len(ids)==len(nodes) and all(ids[n]==i for n,i in rig['nodeIndex'].items())
    seen=set()
    def visit(i):
        assert i not in seen
        seen.add(i)
        for child in nodes[i].get('children',[]):visit(child)
    visit(root)
    assert len(seen)==len(nodes)
    for n,item in rig['authoring'].items():
        assert ids[n] in nodes[ids[item['parent']]]['children'],n
    for n in ('DRIVER_EYES','SEAT_L','SEAT_R','BODY_DATUM','PTO','HEADLIGHT_L','HEADLIGHT_R'):
        assert n in rig['sockets']
    assert sum(n.startswith('AUX_LENS_') for n in ids)==8
    assert sum(n.startswith('RIM_') for n in ids)==(10 if name=='FT154' else 6)
    assert len(rig['fasteners'])==8
    assert set(bindings[name+'.glb']['slots'])=={v['name'] for v in doc['materials']}
    tris=[]
    for m in doc['meshes']:
        p,=m['primitives']
        pos=read(p['attributes']['POSITION'])
        normals=read(p['attributes']['NORMAL'])
        idx=read(p['indices'])
        assert len(idx)%3==0 and max(idx)<len(pos)//3 and len(pos)==len(normals)
        assert all(math.isfinite(x) for x in pos)
        assert all(.9998<x*x+y*y+z*z<1.0002 for x,y,z in zip(*[iter(normals)]*3))
        tris.append(len(idx)//3)
    total=sum(tris[o['mesh']] for o in nodes if 'mesh' in o)
    assert total==variant['stats']['triangles'] and total>12000000
    assert sum(tris)==variant['stats']['distinctTriangles']
    clip,=doc['animations']
    tracks={}
    for c in clip['channels']:
        sam=clip['samplers'][c['sampler']]
        t=read(sam['input']);a=read(sam['output']);p=c['target']['path']
        assert all(u<v for u,v in zip(t,t[1:])) and t[0]>=0
        data=list(zip(*[iter(a)]*(4 if p=='rotation' else 3)))
        assert len(data)==len(t)
        if p=='rotation':
            assert all(abs(sum(x*x for x in q)-1)<1.e-5 for q in data)
            assert all(sum(x*y for x,y in zip(u,v))>-.00001 for u,v in zip(data,data[1:]))
        tracks[nodes[c['target']['node']]['name'],p]=dict(zip((round(v*30+1,3) for v in t),data))
    # Reconstruct both ends of every oriented link using the actual exported
    # quaternion. +Y glTF is the local long axis of a link.
    pitch=rig['checks']['chain_mm']/32000.
    for k,sign in [('L',-1),('R',1)]:
        assert abs(tracks['GLASS_'+k,'translation'][35][1]-tracks['GLASS_'+k,'translation'][1][1]+.558)<1.e-5
        for f,q in tracks['TILT_FRONT','rotation'].items():
            angle=-2*math.atan2(q[0],q[3])
            assert -.00001<=angle<=math.radians(62.001)
            last=(sign*.605,1.001,.065)
            for i in range(32):
                label='CHECK_%s_%02d'%(k,i)
                p=tracks[label,'translation'][f]
                x,y,z,w=tracks[label,'rotation'][f]
                normal=(2*(x*y-z*w),1-2*(x*x+z*z),2*(y*z+x*w))
                a,b=[tuple(u+j*pitch*v*.5 for u,v in zip(p,normal)) for j in (-1,1)]
                assert math.dist(a,last)<.00001,(label,f,a,last)
                last=b
            tip=(sign*.605,.783+.526*math.sin(angle)+.462*math.cos(angle),
                 -.628+.526*math.cos(angle)-.462*math.sin(angle))
            assert math.dist(tip,last)<.00001,(last,tip)
    print(name,total,'triangles,',len(nodes),'nodes,',len(tracks),'tracks, SHA-256 OK')
for key,variant in catalog['variants'].items():verify(key,variant)
