"""Bake the project ATC250ES GLB into MG2 input. Run with Python, NumPy and SciPy."""
import collections
import json
from pathlib import Path
import struct
import sys
import zlib
import numpy as np
from scipy.spatial.transform import Rotation

b = Path(sys.argv[1]).read_bytes()
n = struct.unpack_from('<I', b, 12)[0]
doc = json.loads(b[20:20+n])
blob = b[28+n:]
parts = collections.defaultdict(list)


def read(i, width):
    a = doc['accessors'][i]
    v = doc['bufferViews'][a['bufferView']]
    assert 'byteStride' not in v and 'sparse' not in a
    t = {5126:'<f4', 5125:'<u4', 5123:'<u2', 5121:'u1'}[a['componentType']]
    off = v.get('byteOffset',0) + a.get('byteOffset',0)
    return np.frombuffer(blob, t, a['count']*width, off).reshape(-1,width)


def visit(i, parent, group):
    node = doc['nodes'][i]
    assert 'matrix' not in node
    mat = np.eye(4)
    mat[:3,:3] = Rotation.from_quat(node.get('rotation',[0,0,0,1])).as_matrix()*node.get('scale',[1]*3)
    mat[:3,3] = node.get('translation',[0]*3)
    mat = parent @ mat
    name = node['name']
    if name == 'ATC_STEERING':
        group = 1
    if name.startswith(('ATC_WHEEL_', 'ATC_TIRE_SPIN_', 'ATC_LIVE_REAR_AXLE')):
        group = 2 if 'FRONT' in name else 3
        print(name, mat[:3,3])
    if 'mesh' in node:
        for p in doc['meshes'][node['mesh']]['primitives']:
            assert p.get('mode',4) == 4
            a = p['attributes']
            pos = read(a['POSITION'],3) @ mat[:3,:3].T + mat[:3,3]
            normals = read(a['NORMAL'],3) @ np.linalg.inv(mat[:3,:3])
            normals /= np.maximum(1e-9,np.linalg.norm(normals,axis=1,keepdims=True))
            parts[group,p['material']].append((np.hstack((pos,normals)),read(p['indices'],1)) )
    for j in node.get('children',[]):
        visit(j,mat,group)


for i in doc['scenes'][doc.get('scene',0)]['nodes']:
    visit(i,np.eye(4),0)
# Delta coding of the raw uint32 bit patterns in separate byte planes.
# Reversible even for floats. The APK's ordinary deflate does the compression.
def encode(a):
    words = np.ascontiguousarray(a).view('<u4')
    base = np.zeros((1,words.shape[1]),dtype='<u4')
    delta = np.diff(words,axis=0,prepend=base)
    return delta.view('u1').T.copy().tobytes()


data = bytearray(struct.pack('<I',len(parts)))
total = 0
for (group,mat),meshes in sorted(parts.items()):
    pbr = doc['materials'][mat]['pbrMetallicRoughness']
    color = pbr['baseColorFactor'][:3]+[pbr.get('roughnessFactor',1)]
    vertices, indices, count = [], [], 0
    for v,ids in meshes:
        vertices.append(v)
        indices.append(ids.astype('<u4')+count)
        count += len(v)
    ids = np.concatenate(indices)
    total += ids.size//3
    data += struct.pack('<III4f',group,count,ids.size,*color)
    data += encode(np.concatenate(vertices).astype('<f4')) + encode(ids.astype('<u4'))
print(total, 'triangles',len(data),'bytes')
Path(__file__).with_name('red.bin').write_bytes(zlib.compress(data,9))
