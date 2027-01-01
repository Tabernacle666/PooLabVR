"""Lara17 surface and offline checks. Run from the repo root with NumPy/SciPy.

Landmarks are (part, local skin vertex) in the same order as LaraReview.
Sample any posed arrays directly. No interpolation across an armpit or between
the thighs. The iliac and clavicular points are external garment landmarks.
"""
import json
from pathlib import Path
import numpy as np
from scipy.spatial import cKDTree
from dress import mannequin


class Body:
    def __init__(self, root=Path('art/social')):
        self.parts = list(mannequin(root))
        if [part for part, *_ in self.parts] != [0, 1, 2]:
            raise ValueError('Expected torso, legs and face in R17A order')
        self.bind = [x[0] for _, x, _, _ in self.parts]
        data = json.loads((root / 'Lara17.landmarks.json').read_text())
        self.points = data['points']
        # Match Layout::collisionItems, retaining the first flat ID on a cut.
        _, first, inv = np.unique(np.vstack(self.bind), axis=0,
                                  return_index=True, return_inverse=True)
        self.ids = first[inv.ravel()]
        self.base = np.cumsum([0] + list(map(len, self.bind)))
        self.faces = np.vstack([self.ids[self.base[g] + f.astype(int)]
                                for g, _, _, f in self.parts])

    def sample(self, posed=None):
        xyz = self.bind if posed is None else posed
        return {name: xyz[g][k] for name, (g, k) in self.points.items()}

    def pubic_profile(self, posed=None):
        """Front centre seam in material order from the saddle toward the waist."""
        xyz = self.bind if posed is None else posed
        bind = np.vstack(self.bind)
        # Follow actual welded edges, including equal-height rows and the
        # torso cut. Sorting by height would backtrack at the saddle.
        edges = np.stack((self.faces, np.roll(self.faces, -1, axis=1)), axis=2).reshape(-1, 2)
        edges = edges[(bind[edges, 0] == 0).all(axis=1)]
        part, index = self.points['saddle']
        path = [self.ids[self.base[part]+index]]
        waist = self.sample()['waist.R'][1]
        while bind[path[-1], 1] < waist:
            options = [i for i in edges[edges[:, 0] == path[-1], 1] if i not in path]
            if len(path) == 1 and options:
                options = [min(options, key=lambda i: bind[i, 2])]
            if len(options) != 1:
                raise ValueError('Broken or ambiguous sagittal seam')
            path.append(options[0])
        return np.vstack(xyz)[path]

    def check(self):
        weights = np.vstack([w for _, _, w, _ in self.parts])
        xyz = np.vstack(self.bind)
        if not np.array_equal(weights, weights[self.ids]):
            raise ValueError('Rig mismatch at skin seam')
        for g, x, _, _ in self.parts:
            start, end = self.base[g:g+2]
            shared = self.ids[start:end] != np.arange(start, end)
            if np.any(x[:, shared] != xyz[self.ids[start:end][shared]]):
                raise ValueError(f'Open skin seam in part {g}')
        tri = xyz[self.faces]
        if np.any(~np.cross(tri[:, 1]-tri[:, 0], tri[:, 2]-tri[:, 0]).any(axis=1)):
            raise ValueError('Degenerate skin triangle')
        edges = np.stack((self.faces, np.roll(self.faces, -1, axis=1)), axis=2).reshape(-1, 2)
        oriented, count = np.unique(edges, axis=0, return_counts=True)
        if np.any(count != 1) or not np.array_equal(oriented, np.unique(edges[:, ::-1], axis=0)):
            raise ValueError('Open, reversed or non-manifold skin edge')
        m = self.sample()
        for name, pt in m.items():
            if name.endswith('.R') and not np.array_equal(pt * [-1, 1, 1], m[name[:-1]+'L']):
                raise ValueError(f'Asymmetric landmark {name}')
        legs = self.bind[1]
        if m['saddle'][1] != legs[legs[:, 0] == 0, 1].min():
            raise ValueError('Saddle left the centre seam')
        if not np.any((self.pubic_profile() == m['pubic_front']).all(axis=1)):
            raise ValueError('Pubic landmark left the front profile')
        torso = self.bind[0]
        tissue = self.parts[0][2][:, 0] == 23
        for side, sign in [('L', -1), ('R', 1)]:
            if m['bust_apex.'+side][2] != torso[tissue & (sign*torso[:, 0] > 0), 2].min():
                raise ValueError(f'Wrong bust apex {side}')
        return len(np.unique(self.ids))


def crossings(body, posed):
    """Count strict edge/triangle crossings of disjoint triangles in the fitting region."""
    xyz = np.vstack(posed)
    tri = xyz[body.faces]
    # Include triangles straddling the saddle and the upper thorax.
    lo = body.sample()['saddle'][1]
    hi = body.bind[0][body.parts[0][2][:, 0] == 1, 1].max()
    keep = (tri[:, :, 1].max(1) >= lo) & (tri[:, :, 1].min(1) <= hi)
    ids, tri = body.faces[keep], tri[keep]
    low, high = tri.min(1), tri.max(1)
    centre = tri.mean(1)
    radius = np.linalg.norm(tri-centre[:, None], axis=2).max(1)
    tree = cKDTree(centre)
    # Batch the spatial queries, including faces at both ends of a cut.
    def dot(a, b):
        return np.einsum('ij,ij->i', a, b)

    def cuts(t, face):
        a, b, c = face.transpose(1, 0, 2)
        e, f = b-a, c-a
        hit = np.zeros(len(a), dtype=bool)
        for k in range(3):
            u = t[:, k]-a
            d = t[:, (k+1) % 3]-t[:, k]
            p, q = np.cross(d, f), np.cross(u, e)
            det = dot(e, p)
            s = np.sign(det)
            x, y, z = s*dot(u, p), s*dot(d, q), s*dot(f, q)
            hit |= (x > 0) & (y > 0) & (x+y < abs(det)) & (z > 0) & (z < abs(det))
        return hit

    count = 0
    limit = radius.max()
    for row in np.array_split(np.arange(len(ids)), int(np.ceil(np.sqrt(len(ids))))):
        near = tree.query_ball_point(centre[row], radius[row]+limit)
        i, j = np.repeat(row, list(map(len, near))), np.concatenate(near).astype(int)
        take = (i < j) & ((low[i] < high[j]) & (low[j] < high[i])).all(1)
        i, j = i[take], j[take]
        separate = ~(ids[i, :, None] == ids[j, None, :]).any((1, 2))
        a, b = tri[i[separate]], tri[j[separate]]
        count += np.count_nonzero(cuts(a, b) | cuts(b, a))
    return count


if __name__ == '__main__':
    body = Body()
    print(body.check(), 'physical vertices,', len(body.faces), 'triangles')
    for label, pt in body.sample().items():
        print(label, np.round(1000*pt, 2), 'mm')
    for breath in (0, 1):
        posed = []
        for _, x, w, _ in body.parts:
            weight = ((w[:, :4] == 23)*w[:, 4:]).sum(1)/w[:, 4:].sum(1)
            # Same channel 23 displacement as LaraReview with the thorax fixed.
            posed.append(x[0]+weight[:, None]*[0, .0047*breath, -.007*breath])
        n = crossings(body, posed)
        print('Breath', breath, 'crossing pairs', n)
        if n:
            raise SystemExit('Inspect skin before fitting')
