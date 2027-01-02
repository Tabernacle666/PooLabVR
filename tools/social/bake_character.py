"""Blender 4.3, scipy. From repo root:
blender -b art/social/Lara-Marche09.blend --python-exit-code 1 -P tools/social/bake_character.py -- /path/to/makehuman/data

MakeHuman hm08 meshes and targets (CC0), makehumancommunity/makehuman
a8bc2d54ff0ac92e78ff71431b1023eda42bf482. Only the precomputed correspondence
is needed in game. Lara's original packed coordinates are the JJ endpoint.
"""
from pathlib import Path
import struct
import sys
import numpy as np
from scipy import sparse
from scipy.sparse.linalg import spsolve

# Reuse the exporter's actual armature, standing pose, coordinate system
# and Catmull-Clark level. Stop before it creates any Take 15 files.
export = Path(__file__).with_name('export.py').read_text()
exec(export.split('palette=')[0])
sit(0)
mh = Path(sys.argv[sys.argv.index('--')+1])
native = np.array([v.co[:] for v in body.data.vertices])
base = np.array([s.split()[1:] for s in (mh/'3dobjs/base.obj').read_text().splitlines()
                 if s.startswith('v ')][:len(native)], float)

def morph(name):
    rows = np.loadtxt(mh/'targets'/(name+'.target'))
    rows = rows[rows[:,0] < len(base)]  # exclude helper geometry
    d = np.zeros_like(base)
    d[rows[:,0].astype(int)] = rows[:,1:]
    return d

base += morph('macrodetails/caucasian-female-young')
cup = 'breast/female-young-averagemuscle-averageweight-{}cup-averagefirmness'
small, large = [morph(cup.format(size)) for size in ('min','max')]
# Use MakeHuman's entire anterior thorax between its attachment landmarks,
# including the sternum and the fold. Transfer Lara's proportions at the
# perimeter via harmonic extension; no vertex inside comes from her JJ bust.
support = np.any((small!=0)|(large!=0),axis=1)
lo, hi = base[support].min(0), base[support].max(0)
inside = np.all((base[:,:2]>=lo[:2])&(base[:,:2]<=hi[:2]),axis=1)&(base[:,2]>=lo[2])
edges = np.array([e.vertices[:] for e in body.data.edges])
i,j = edges.T
adj = sparse.csr_matrix((np.ones(len(i)),(i,j)),shape=(len(base),)*2)
adj += adj.T
lap = sparse.csgraph.laplacian(adj).tocsr()
# One ring beyond the last affected quad follows the original skin.
inside |= (adj@support.astype(float))>0
boundary = (~inside)&((adj@inside.astype(float))>0)
def fit(points):
    rest = points[:,[0,2,1]]*[.1,-.1,.1]  # decimetres -> Blender metres
    registration = native-rest
    registration[inside] = spsolve(lap[inside][:,inside],
                                    -lap[inside][:,boundary]@registration[boundary])
    out = native.copy()
    out[inside] = (rest+registration)[inside]
    return out

def posed():
    return np.rint(data(body)[0][:,[0,2,1]]*[-16000,16000,16000]).astype(np.int32)

ref = posed()

key = body.shape_key_add(name='MakeHuman torso',from_mix=False)
key.value = 1
samples = {}
# A uses the minimum, D the unmodified adult female. G is midway from
# D to the full MakeHuman target. G through JJ converge on Lara's mesh.
for label,model in zip('ADG',(base+small,base,base+large/2)):
    key.data.foreach_set('co',fit(model).astype('f').ravel())
    body.data.update()
    b.context.view_layer.update()
    samples[label] = posed()-ref

# Native, paired targets operate on all the same hm08 IDs. Evaluate through
# Lara's rig before exporting, including at the border of the lip patch.
targets = {
    'chinWidth':'chin-width', 'chinHeight':'chin-height', 'chinDepth':'chin-prominent',
    'noseLength':'nose-scale-vert', 'noseWidth':'nose-scale-horiz', 'noseTip':'nose-scale-depth',
    'noseWing':'nose-nostrils-width', 'tipLift':'nose-point',
    'mouthWidth':'mouth-scale-horiz', 'mouthHeight':'mouth-scale-vert', 'lipDepth':'mouth-scale-depth',
    'corners':'mouth-angles', 'lipTop':'mouth-upperlip-volume', 'lipBottom':'mouth-lowerlip-volume'
}
for name, stem in targets.items():
    suffixes = ('down','up') if stem in ('nose-point','mouth-angles') else ('decr','incr')
    for sign,suffix in zip('-+',suffixes):
        delta=morph(stem.split('-')[0]+'/'+stem+'-'+suffix)
        model=native+delta[:,[0,2,1]]*[.1,-.1,.1]
        key.data.foreach_set('co',model.astype('f').ravel())
        body.data.update()
        b.context.view_layer.update()
        samples[sign+name]=posed()-ref


def skin():
    for ext in ('bin','face'):
        with open('art/social/Lara17.'+ext,'rb') as stream:
            stream.read(4)
            while (group:=stream.read(1)[0])<254:
                rgb,metal,n,m=struct.unpack('<3sBII',stream.read(12))
                stream.seek(m*2,1)
                if group<3 and rgb.hex()=='b87956':
                    rows=np.fromfile(stream,'u1',9*n).reshape(n,9)
                    yield group,rows[:,:6].copy().view('<i2')
                    stream.seek(-9*n,1)
                stream.seek(9*n*(1,9,21,1)[group%4],1)

# Reuse the exact split of the standing mesh into torso, legs and face.
# The clothe01 skin refinements moved vertices, but kept the vertex IDs.
key.value = 0
ref = data(body)[0]
exec(export[export.index('legs=[]'):export.index('# Six intermediate')])
exec(export[export.index('x,n,f,_=legs[0]'):export.index('a0=a')])
groups = [np.unique(f[mask]) for mask in (~(a|c),a,c)]
parts=list(skin())
with open('art/social/Lara17.morph','wb') as out:
    out.write(struct.pack('<4sI',b'MH02',len(samples)))
    for name,delta in samples.items():
        records=[]
        for group,points in parts:
            ids=groups[group]
            if len(ids)!=len(points):raise ValueError((group,len(ids),len(points)))
            local=delta[ids]
            for k in np.flatnonzero(np.any(local,axis=1)):
                records.append(struct.pack('<BH3h',group,k,*local[k]))
        if not records:raise ValueError(name)
        out.write(struct.pack('<16sI',name.encode(),len(records))+b''.join(records))
