"""Compile the St Lawrence hydrographic vectors, relief, signed cell index and optional high-resolution surveys."""

import glob
import os
import zipfile
from pathlib import Path

import numpy as np
import rasterio as rio
import shapely as sh
from affine import Affine
from rasterio.features import rasterize
from scipy import ndimage as nd

S = 24
X, Y = 600, 360
P = 60 * S
dist = np.load("dist.npy")
J, I = np.where(dist < 5.8)
nt = len(J)


def elevation(x, y):
    out = np.zeros(x.shape, "f")
    for path in sorted(glob.glob(os.path.abspath("elevation/0[23]??.zip"))):
        if not zipfile.is_zipfile(path):
            raise ValueError(path)
        with zipfile.ZipFile(path) as f:
            t = next(n for n in f.namelist() if n.endswith(".tif"))
        with rio.open("/vsizip/" + path + "/" + t) as src:
            l, b, r, u = src.bounds
            if r < -74.5 or b > 50.7 or u < 45.0:
                continue
            mask = (x >= l) & (x < r) & (y >= b) & (y < u)
            if not mask.any():
                continue
            xx, yy = ~src.transform * (x[mask], y[mask])
            data = src.read(1)
            out[mask] = nd.map_coordinates(
                np.maximum(0, data),
                [yy - 0.5, xx - 0.5],
                order=1,
                mode="nearest",
                output=np.float32,
            )
    return out


def base():
    # Shared endpoints have the same coordinates in both cells.
    i = I[:, None, None] * S + np.arange(S + 1)[None, None, :]
    j = J[:, None, None] * S + np.arange(S + 1)[None, :, None]
    x, y = np.broadcast_arrays(i / P - 75, j / P + 45)
    z = elevation(x, y)
    np.save("z", z)
    print("terrain", z.shape, z.max(), flush=True)


def vectors():
    water = sh.from_wkb(Path("water.wkb").read_bytes())
    # Retain physical shorelines, not internal work unit boundaries.
    water = sh.simplify(water, 0.000006, preserve_topology=True)
    print("vertices", sh.get_num_coordinates(water), flush=True)
    land = np.zeros((Y * S + 1, X * S + 1), dtype="u1")

    def sample(offset):
        return rasterize(
            [(water, 1)],
            out_shape=land.shape,
            transform=Affine(1 / P, 0, -75 + offset / P, 0, 1 / P, 45 + offset / P),
            dtype="uint8",
        )

    nodes = sample(-0.5)
    cells = sample(0)
    iy = J[:, None, None] * S + np.arange(S)[None, :, None]
    ix = I[:, None, None] * S + np.arange(S)[None, None, :]
    wet = cells[iy, ix]
    del cells
    print("mask", wet.mean(), flush=True)
    # The sparse cache stores exact segments in every bin within 42 m.
    rings = sh.get_parts(sh.boundary(water))
    pts, ids = sh.get_coordinates(rings, return_index=True)
    seg = np.column_stack((pts[:-1], pts[1:]))[np.diff(ids) == 0]
    seg = np.rint(seg * 1e7).astype("<i4")
    p = (seg.reshape(-1, 2, 2) * 1e-7 + [75, -45]) * P
    lo = np.floor(p.min(1) - [0.88, 0.56]).astype(int)
    hi = np.floor(p.max(1) + [0.88, 0.56]).astype(int)
    keep = (hi[:, 0] >= 0) & (hi[:, 1] >= 0) & (lo[:, 0] < X * S) & (lo[:, 1] < Y * S)
    lo, hi, p, seg = lo[keep], hi[keep], p[keep], seg[keep]
    lut = np.full((Y, X), -1, "i")
    lut[J, I] = np.arange(nt)
    out = []
    for a in range(0, len(lo), 50000):
        L = lo[a : a + 50000]
        span = hi[a : a + 50000] + 1 - L
        n = np.prod(span, axis=1)
        b = np.repeat(np.arange(len(n)), n)
        m = np.arange(len(b)) - np.repeat(n.cumsum() - n, n)
        x = L[b, 0] + m % span[b, 0]
        y = L[b, 1] + m // span[b, 0]
        k = lut[(y // S) % Y, (x // S) % X]
        ok = (k >= 0) & (x >= 0) & (x < X * S) & (y >= 0) & (y < Y * S)
        out.append(
            np.column_stack(
                ((k[ok] * S + y[ok] % S) * S + x[ok] % S, b[ok] + a)
            ).astype("i")
        )
    refs = np.concatenate(out)
    del out
    used, rev = np.unique(refs[:, 1], return_inverse=True)
    seg = seg[used]
    refs[:, 1] = rev
    order = np.argsort(refs[:, 0], kind="stable")
    edges = refs[order, 1].astype("<u4")
    ends = np.cumsum(np.bincount(refs[:, 0], minlength=wet.size), dtype="<u4")
    print(
        "segments",
        len(seg),
        "refs",
        len(edges),
        "max bin",
        np.diff(ends).max(),
        flush=True,
    )
    np.savez(
        "vectors",
        ends=ends | (wet.ravel().astype("<u4") << 31),
        edges=edges,
        seg=seg,
        wet=wet,
    )
    # Conservative coarse distance for broad-phase checks. The exact sign near
    # water is resolved by the edges even for islands with no wet corner.
    touched = np.diff(ends, prepend=0).reshape(nt, S, S) > 0
    cells = np.zeros_like(nodes)
    cells[iy, ix] = touched
    bank = np.zeros((nt, S + 1, S + 1), "i2")
    ix = I[:, None, None] * S + np.arange(S + 1)[None, None, :]
    for j in range(0, Y, 20):
        where = (J >= j) & (J < j + 20)
        if not where.any():
            continue
        a = max(0, j * S - 100)
        b = (j + 20) * S + 102
        tmp = nd.distance_transform_edt(~cells[a:b].astype(bool), sampling=(77.2, 50.0))
        iy = J[where, None, None] * S + np.arange(S + 1)[None, :, None]
        magn = np.clip(tmp[iy - a, ix[where]], 1, 4095).astype("i2")
        bank[where] = np.where(nodes[iy, ix[where]], magn, -magn)
    np.save("bank", bank)


if __name__ == "__main__":
    base()
    vectors()
