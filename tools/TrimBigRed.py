"""Discard only indices buried in the unmodified, opaque rotating tyre."""
import hashlib
import json
import math
import struct
import sys
from pathlib import Path


def trim(path):
    raw = path.read_bytes()
    # PATCH-014 uses identical wheel frames, a toroidal carcass with aligned
    # rings and shared 16-bit indices. Leave custom/revised packages alone.
    if hashlib.sha256(raw).hexdigest() != 'fef33e93a367ca583b623ab050c55afb34e83451d33094a0843c005a84a3eb1b':
        return
    end = 20 + struct.unpack_from('<I', raw, 12)[0]
    doc = json.loads(raw[20:end])
    binary = bytearray(raw[end:])

    def view(index):
        a = doc['accessors'][index]
        v = doc['bufferViews'][a['bufferView']]
        return 8 + v.get('byteOffset', 0) + a.get('byteOffset', 0), a

    def primitive(part):
        node = next(n for n in doc['nodes'] if n['name'] == 'FRONT · ' + part)
        p, = doc['meshes'][node['mesh']]['primitives']
        offset, a = view(p['attributes']['POSITION'])
        return list(struct.iter_unpack('<fff', binary[offset:offset+12*a['count']])), p

    body, _ = primitive('rubber carcass')
    rows = {}
    for x, y, z in body:
        rows.setdefault(x, []).append(math.hypot(y, z))
    # Inscribed support of each polygonal ring. Intersect the half-spaces
    # of the outer profile chords so all convex combinations stay inside.
    # Below the widest ring the inner wall is tested separately.
    rings = {0.: rows[0.]}
    for x, y in zip(sorted(x for x in rows if x > 0), sorted((x for x in rows if x < 0), reverse=True)):
        assert abs(x+y) < 2**-23
        rings[min(x, -y)] = rows[x] + rows[y]
    assert len(rings) == 49
    apex = max(rings)
    waist = min(rings[apex])
    outer = sorted((x, min(r)*math.cos(math.pi/len(rings[0.])))
                   for x, r in rings.items() if min(r) >= waist)
    inner = [(x, max(r)) for x, r in rings.items() if min(r) < waist]
    inner.sort()
    inner.append((apex, max(rings[apex])))
    margin = 8 * 2**-23  # float32 transform tolerance in metres
    removed = 0
    for part in ('cut chevron tread blocks', 'shoulder lugs', 'molded sidewall rings'):
        vertices, primitive_data = primitive(part)
        offset, indices = view(primitive_data['indices'])
        assert indices['componentType'] == 5123
        inside = []
        for x, y, z in vertices:
            x = abs(x) + margin
            r = math.hypot(y, z) + margin
            inside.append(x < apex and all((r-a)*(v-u) < (b-a)*(x-u)
                          for (u, a), (v, b) in zip(outer, outer[1:])))

        def buried(i, j, k):
            if not (inside[i] and inside[j] and inside[k]):
                return False
            points = vertices[i], vertices[j], vertices[k]
            width = max(abs(x) for x, y, z in points) + margin
            bore = next(r for x, r in inner if x >= width) + margin
            # Projection bounds the minimum radius over the entire face.
            dy = sum(y for x, y, z in points)
            dz = sum(z for x, y, z in points)
            return min(y*dy+z*dz for x, y, z in points) > bore*math.hypot(dy, dz)

        src = binary[offset:offset+2*indices['count']]
        kept = b''.join(struct.pack('<HHH', *face) for face in struct.iter_unpack('<HHH', src)
                        if not buried(*face))
        removed += (len(src)-len(kept))//6
        binary[offset:offset+len(kept)] = kept
        indices['count'] = len(kept)//2
    encoded = json.dumps(doc, separators=(',', ':')).encode()
    encoded += b' ' * (-len(encoded) % 4)
    path.write_bytes(struct.pack('<4sIII4s', b'glTF', 2, 20+len(encoded)+len(binary),
                                 len(encoded), b'JSON') + encoded + binary)
    print('Big Red hidden triangles removed:', 3*removed)


if __name__ == '__main__':
    trim(Path(sys.argv[1]))
