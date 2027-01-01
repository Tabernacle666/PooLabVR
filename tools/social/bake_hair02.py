"""Bake the seven Hair02 rest distributions. Requires NumPy and SciPy only offline."""
from pathlib import Path
import struct
import numpy as np
from scipy.spatial import cKDTree
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

ART = Path(__file__).resolve().parents[2] / 'art/social'
COUNTS = (35190, 55861, 88674, 140761, 223444, 354695, 563044)
METRIC = np.float32(1.6002) / (np.float32(1.806) - np.float32(.0159375))
UNIT = METRIC / 16000.
Q = np.iinfo(np.uint16).max


def dot(a, b):
    return np.einsum('...i,...i->...', a, b)


def skin():
    # Same two reference meshes and float conversion as LaraReview::Load.
    for suffix in ('.bin', '.face'):
        with (ART / ('Lara17' + suffix)).open('rb') as f:
            f.read(4)
            while (group := f.read(1)[0]) < 254:
                colour, nv, ni = struct.unpack('<4sII', f.read(12))
                ids = np.fromfile(f, '<u2', ni).reshape(-1, 3)
                data = np.fromfile(f, '3i2,3i1', nv)['f0']
                f.seek(9 * nv * (1, 9, 21, 1)[group & 3] - 9 * nv, 1)
                if group:
                    continue
                p = (data.astype(np.float32) * METRIC / 16000).astype(float)
                if nv == 28226 and colour[:3] == bytes.fromhex('301911'):
                    rim = p[31*112:32*112]
                if colour[:3] == bytes.fromhex('b87956'):
                    return rim, p, ids
    raise ValueError('Missing Lara17 scalp')


def surface():
    # HairScalp::measure, including clipping and original face order.
    rim, p, ids = skin()
    axis = (rim[28, 2] + rim[84, 2]) / 2

    def angle(v):
        return np.arctan2(v[:, 0], v[:, 2] - axis) % (2*np.pi)

    heights = p[:, 1] - np.interp(angle(p), angle(rim), rim[:, 1], period=2*np.pi)
    a, b = ids.ravel(), np.roll(ids, -1, axis=1).ravel()
    ok = (heights[a] > 0) & (heights[b] > 0)
    graph = coo_matrix((ok[ok], (a[ok], b[ok])), shape=(len(p), len(p)))
    _, labels = connected_components(graph, directed=False)
    head = labels == labels[np.argmax(p[:, 1])]
    faces, weights = [], []
    for tri in ids[head[ids].any(axis=1)]:
        poly = []
        h = heights[tri]
        eye = np.eye(3)
        for i in range(3):
            if (h[i-1] > 0) != (h[i] > 0):
                poly.append(eye[i-1] + (eye[i]-eye[i-1]) * (h[i-1]/(h[i-1]-h[i])))
            if h[i] > 0:
                poly.append(eye[i])
        for i in range(2, len(poly)):
            faces.append(tri)
            weights.append([poly[0], poly[i-1], poly[i]])
    faces, weights = np.array(faces), np.array(weights)
    xyz = weights @ p[faces]
    area = np.linalg.norm(np.cross(xyz[:, 1]-xyz[:, 0], xyz[:, 2]-xyz[:, 0]), axis=1)/2
    ok = area > 0
    return p, faces[ok], weights[ok], xyz[ok], area[ok]


def seed(xyz, area, n):
    # Partition each triangle along its longest edge, proportionally
    # to the number of leaves on either side, as in faf8aac.
    ends = np.rint(n * area.cumsum() / area.sum()).astype(int)
    sizes = np.diff(ends, prepend=0)
    owner = np.repeat(np.arange(len(xyz)), sizes)
    roots = np.empty((n, 3))
    live = sizes > 0
    tris, count, start = xyz[live], sizes[live], (ends-sizes)[live]
    while len(count):
        leaf = count == 1
        roots[start[leaf]] = tris[leaf].mean(axis=1)
        count, start, tris = count[~leaf], start[~leaf], tris[~leaf]
        e = tris - np.roll(tris, -1, axis=1)
        longest = dot(e, e).argmax(axis=1)
        a, b, c = (tris[np.arange(len(count)), (longest+i) % 3] for i in range(3))
        left = count // 2
        m = a + (b-a) * (left/count)[:, None]
        tris = np.concatenate([np.stack([a, m, c], 1), np.stack([m, b, c], 1)])
        start = np.r_[start, start+left]
        count = np.r_[left, count-left]
    return roots, owner


class Surface:
    def __init__(self):
        self.p, self.faces, self.weights, self.xyz, self.area = surface()
        self.origin = self.xyz[:, 0]
        self.edges = self.xyz[:, 1:] - self.origin[:, None]
        self.dual = np.linalg.pinv(self.edges)
        # Also include both clipped pieces of the same original triangle.
        around = {}
        for i, tri in enumerate(self.faces):
            for v in tri:
                around.setdefault(v, set()).add(i)
        ring = [sorted(set.union(*(around[v] for v in tri))) for tri in self.faces]
        self.sizes = np.array(list(map(len, ring)))
        self.neighbours = np.concatenate(ring)
        self.start = self.sizes.cumsum()-self.sizes

    def uv(self, x, t):
        return np.einsum('ij,ijk->ik', x-self.origin[t], self.dual[t])

    def position(self, uv, t):
        return self.origin[t] + np.einsum('ij,ijk->ik', uv, self.edges[t])

    def project(self, x, owner):
        uv = self.uv(x, owner)
        out = np.flatnonzero((uv.min(axis=1) < 0) | (uv.sum(axis=1) > 1))
        # Reproject crossing points onto the closest adjacent triangle,
        # including its edges. The clipped hairline is a closed boundary.
        if len(out):
            old = owner[out]
            sizes = self.sizes[old]
            starts = sizes.cumsum()-sizes
            t = self.neighbours[np.arange(sizes.sum()) + np.repeat(self.start[old]-starts, sizes)]
            y = np.repeat(x[out], sizes, axis=0)
            u = self.uv(y, t)
            d = self.position(u, t)-y
            best = np.where((u.min(axis=1) >= 0) & (u.sum(axis=1) <= 1), dot(d, d), np.inf)
            corners = np.eye(3)[:, 1:]
            for i in range(3):
                a = self.xyz[t, i-1]
                edge = self.xyz[t, i]-a
                f = np.clip(dot(y-a, edge)/dot(edge, edge), 0, 1)[:, None]
                d = y-a-f*edge
                dist = dot(d, d)
                take = dist < best
                best[take] = dist[take]
                u[take] = corners[i-1] + f[take]*(corners[i]-corners[i-1])
            minimum = np.minimum.reduceat(best, starts)
            hits = np.where(best == np.repeat(minimum, sizes), np.arange(len(t)), len(t))
            pick = np.minimum.reduceat(hits, starts)
            owner[out], uv[out] = t[pick], u[pick]
        return self.position(uv, owner), uv

    def packed(self, uv, t):
        # UNORM16 in the clipped triangle. Verify the spacing on the same
        # float barycentrics the renderer will read, after quantization.
        q = np.rint(uv*Q).astype(np.int32)
        q[:, 1] = np.minimum(q[:, 1], Q-q[:, 0])
        w = self.weights[t]
        b = w[:, 0] + np.einsum('ij,ijk->ik', q/Q, w[:, 1:]-w[:, :1])
        v = self.p[self.faces[t]]
        x = v[:, 0] + np.einsum('ij,ijk->ik', b[:, 1:].astype(np.float32), v[:, 1:]-v[:, :1])
        minimum = cKDTree(x).query(x, k=[2])[0].min()
        counts = np.bincount(t, minlength=len(self.xyz)).astype('<u4')
        return minimum, counts.tobytes() + q[t.argsort(kind='stable')].astype('<u2').tobytes()


def bake(n):
    mesh = Surface()
    x, t = seed(mesh.xyz, mesh.area, n)
    pitch = np.sqrt(mesh.area.sum()/n)
    # Target square-lattice spacing. Start with half a Lara17 vertex
    # quantum at the coarsest pitch and preserve the relative tolerance
    # at every level, including the final coordinate quantization.
    limit = pitch - UNIT/2 * np.sqrt(COUNTS[0]/n)
    prev = x
    iteration = age = 0
    while True:
        i, j = cKDTree(x).query_pairs(pitch, output_type='ndarray').T
        d = x[i]-x[j]
        dist = np.sqrt(dot(d, d))
        if dist.min(initial=pitch) >= limit:
            minimum, records = mesh.packed(mesh.uv(x, t), t)
            if minimum >= limit:
                print(n, iteration, 'min mm', minimum*1000, flush=True)
                return records
        # Equal and opposite pair corrections, averaged over contacts.
        # Restart the extrapolation when it opposes the descent direction.
        push = d * ((pitch-dist)/(2*dist))[:, None]
        step = np.column_stack([np.bincount(i, v, n)-np.bincount(j, v, n) for v in push.T])
        degree = np.bincount(i, minlength=n)+np.bincount(j, minlength=n)
        step /= np.maximum(1, degree)[:, None]
        delta = x-prev
        if dot(delta, step).sum() <= 0:
            age = 0
        trial = x + step + (age/(age+3))*delta
        prev = x
        x, _ = mesh.project(trial, t)
        age += 1
        iteration += 1


if __name__ == '__main__':
    from concurrent.futures import ProcessPoolExecutor
    with ProcessPoolExecutor(max_workers=len(COUNTS)) as pool:
        blocks = list(pool.map(bake, COUNTS))
    _, faces, _, _, _ = surface()
    target = ART / 'Lara17.roots'
    tmp = target.with_suffix('.roots.tmp')
    with tmp.open('wb') as f:
        f.write(struct.pack('<4sI7I', b'HR01', len(faces), *COUNTS))
        f.write(faces.astype('<u2').tobytes())
        for block in blocks:
            f.write(block)
    tmp.replace(target)
