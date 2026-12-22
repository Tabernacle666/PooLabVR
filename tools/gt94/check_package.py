"""Run from the repository root before committing a new GT94 package."""
import json
import math
import struct
import zipfile

with zipfile.ZipFile('patches/GT94.zip') as package:
    data = package.read('GT94.glb')
magic, version, length, size, kind = struct.unpack_from('<4sIII4s', data)
assert (magic, version, length, kind) == (b'glTF', 2, len(data), b'JSON')
g = json.loads(data[20:20+size])
assert len(data) == 28 + size + g['buffers'][0]['byteLength']
names = [node['name'] for node in g['nodes']]
assert names[0] == 'GT94_ROOT'
assert len(names) == len(set(names))
assert g['nodes'][0]['children'] == list(range(1, len(names)))
expected = {'BODY','side','t-top','LIDS','BULBS','STEERING','CRT','CURSOR','RPM','CLUSTER'}
expected.update(prefix + end for prefix in ('GT','RALLY') for end in ('FL','FR','RL','RR'))
expected.update(f'MAP{i}' for i in range(16))
expected.update(f'D{i:02}{j}' for i in range(12) for j in range(7))
expected.update(f'T{i}{j}' for i, count in enumerate((4,4,5,1,4,2,4)) for j in range(count))
assert set(names[1:]) == expected
for node in g['nodes'][1:]:
    mesh = g['meshes'][node['mesh']]
    assert mesh['name'] == node['name']
    for part in mesh['primitives']:
        pos = g['accessors'][part['attributes']['POSITION']]
        if g['materials'][part['material']]['name'] != 'Phosphore':
            normal = g['accessors'][part['attributes']['NORMAL']]
            assert normal['count'] == pos['count'] and normal['type'] == 'VEC3'
            assert normal['componentType'] == 5126
            offset = 28 + size + g['bufferViews'][normal['bufferView']]['byteOffset']
            for x,y,z in struct.iter_unpack('<fff', data[offset:offset+12*normal['count']]):
                assert .999 < x*x+y*y+z*z < 1.001
        idx = g['accessors'][part['indices']]
        assert idx['componentType'] == 5125 and idx['count'] % 3 == 0
        start = 28 + size + g['bufferViews'][idx['bufferView']]['byteOffset']
        indices = struct.unpack_from('<%dI' % idx['count'], data, start)
        assert max(indices) < pos['count']
        assert all(math.isfinite(v) for v in pos['min']+pos['max'])
print('GT94 GLB OK', len(names), 'nodes')
