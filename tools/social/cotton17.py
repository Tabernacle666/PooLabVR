"""Rebuild the two physical Cotton pieces from the unmodified Legacy samples.

Run after style17.py. Accepts both original and cleaned Lara17 archives.
The rig ends with the indices of each continuous elastic band.
"""
from pathlib import Path
import struct
import sys
import numpy as np


def edges(f):
    pairs = np.sort(np.vstack([f[:, [0, 1]], f[:, [1, 2]], f[:, [2, 0]]]), axis=1)
    return np.unique(pairs, axis=0, return_counts=True)


def surface(data, weights, faces):
    # The exporter closed the cut against the body with an inset duplicate
    # of the rim. Only the outer sheet is material in the physical version.
    e, count = edges(faces)
    rim = np.unique(e[count == 1])
    assert np.array_equal(rim, np.arange(len(weights)-len(rim), len(weights)))
    f = faces[faces.max(axis=1) < rim[0]]
    assert len(f)+2*len(rim) == len(faces)
    x = data[0, :, :6].copy().view('<i2').astype(float)
    e, count = edges(f)
    length = np.linalg.norm(x[e[:, 0]] - x[e[:, 1]], axis=1)
    spacing = np.median(length)
    # Clipping a pattern on a triangulation produces arbitrarily small
    # triangles. Collapse short edges to existing samples with the link
    # condition, keeping boundary loops separate and preserving winding.
    adj = [set() for _ in x]
    tris = [set() for _ in x]
    for t, face in enumerate(f.tolist()):
        for v in face:
            tris[v].add(t)
            adj[v].update(u for u in face if u != v)
    border = set(e[count == 1].ravel().tolist())
    f = f.tolist()
    for k in np.argsort(length, kind='stable'):
        if length[k] >= spacing:
            break
        a, b = map(int, e[k])
        if b not in adj[a]:
            continue
        common = tris[a] & tris[b]
        if len(common) != len(adj[a] & adj[b]) or not common:
            continue
        if a in border and b in border and len(common) != 1:
            continue
        # Keep the endpoint that maximizes the worst incident triangle quality.
        keep = None
        best = 0
        for i, j in ((a, b), (b, a)):
            if i in border and j not in border:
                continue
            near = sorted(tris[i] - common)
            if not near:
                continue
            old = np.array([f[t] for t in near])
            p = x[old]
            q = x[np.where(old == i, j, old)]
            def normals(t):
                return np.cross(t[:, 1]-t[:, 0], t[:, 2]-t[:, 0])
            n = normals(q)
            if ((n*normals(p)).sum(1) < 0).any():
                continue
            quality = np.min(np.linalg.norm(n, axis=1) /
                             np.maximum(1, ((q-np.roll(q, 1, axis=1))**2).sum((1, 2))))
            if quality > best:
                best, keep = quality, (i, j)
        if keep is None:
            continue
        a, b = keep
        for t in common:
            for v in f[t]:
                tris[v].remove(t)
            f[t] = None
        for t in tris[a]:
            f[t][f[t].index(a)] = b
            tris[b].add(t)
        for v in adj[a]:
            adj[v].discard(a)
            if v != b:
                adj[v].add(b)
                adj[b].add(v)
        adj[a].clear()
        tris[a].clear()
    used, idx = np.unique(np.asarray([t for t in f if t is not None]), return_inverse=True)
    idx = idx.reshape(-1, 3)
    e, count = edges(idx)
    assert count.max() == 2
    loops = {}
    for i, j in e[count == 1]:
        loops.setdefault(i, set()).add(j)
        loops.setdefault(j, set()).add(i)
    assert all(len(v) == 2 for v in loops.values())
    rings = []
    while loops:
        ring, todo = set(), {next(iter(loops))}
        while todo:
            v = todo.pop()
            ring.add(v)
            todo.update(loops.pop(v) - ring)
        rings.append(sorted(ring))
    # The waistband and underbust hem are the horizontal pattern loops.
    band = min(rings, key=lambda r: np.ptp(x[used[r], 1]))
    return data[:, used], weights[used], idx.astype('<u2'), np.array(band, '<u2')


def bake(root):
    rig = (root/'Lara17.rig').read_bytes()
    offset = 4+9*21*12
    out = bytearray(rig[:offset])
    payload = {}
    bands = []
    for ext in ('bin', 'face'):
        path = root/('Lara17.'+ext)
        src = path.read_bytes()
        buf = bytearray(src[:4])
        p = 4
        while src[p] < 254:
            g, color, metal, v, n = struct.unpack_from('<B3sBII', src, p)
            poses = (1, 9, 21, 1)[g % 4]
            end, tail = p+13+n*2+v*9*poses, offset+4+v*8
            assert struct.unpack_from('<I', rig, offset)[0] == v
            if g < 8:
                buf += src[p:end]
                out += rig[offset:tail]
            if g in (4, 5):
                indices = np.frombuffer(src, '<u2', n, p+13).reshape(-1, 3)
                samples = np.frombuffer(src, 'u1', poses*v*9, p+13+n*2).reshape(poses, v, 9)
                weights = np.frombuffer(rig, 'u1', v*8, offset+4).reshape(v, 8)
                d, w, f, band = surface(samples, weights, indices)
                assert g == 4+len(bands)
                bands.append(band)
                buf += struct.pack('<B3sBII', g+4, color, metal, len(w), f.size)
                buf += f.tobytes()+d.tobytes()
                out += struct.pack('<I', len(w))+w.tobytes()
                print('Cotton', g-4, len(w), 'vertices', len(f), 'triangles', len(band), 'band')
            p, offset = end, tail
        assert p+1 == len(src)
        buf += src[p:]
        payload[path] = buf
    assert len(bands) == 2
    out += b'C17A'
    for band in bands:
        out += struct.pack('<I', len(band))+band.tobytes()
    payload[root/'Lara17.rig'] = out
    for path, data in payload.items():
        path.write_bytes(data)


if __name__ == '__main__':
    bake(Path(sys.argv[1]) if len(sys.argv) > 1 else Path('.'))
