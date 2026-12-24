import collections
import struct

import pyproj
import tifffile as tf

from bake import (
    Affine,
    I,
    J,
    P,
    Path,
    S,
    X,
    Y,
    dist,
    nd,
    np,
    nt,
    os,
    rasterize,
    rio,
    sh,
)


def lidar(cellidx):
    # Four-metre samples in narrow bands. Read only downloaded valid lidar strips.
    from scipy.spatial import cKDTree

    t = cellidx // (S * S)
    x = ((I[t] * S + cellidx % S) + 0.5) / P - 75
    y = ((J[t] * S + cellidx // S % S) + 0.5) / P + 45
    grid = cKDTree(np.c_[x, y])
    cache = {}
    result = {}
    logs = collections.defaultdict(list)
    for fn in ("mnt/ranges.log",):
        if not Path(fn).exists():
            continue
        for r in open(fn):
            if not r.endswith("True\n"):
                continue
            k, a, b, _ = r.split()
            logs[k].append((int(a), int(b)))
    xx, yy = np.meshgrid(np.linspace(-0.5, 0.5, 13) / P, np.linspace(-0.5, 0.5, 17) / P)
    for k, received in sorted(logs.items()):
        file = "mnt/" + k + ".tif"
        with tf.TiffFile(file) as f:
            p = f.pages[0]
            offset = np.array(p.dataoffsets)
            sizes = np.array(p.databytecounts)
        with rio.open(file) as src:
            if src.crs not in cache:
                cache[src.crs] = pyproj.Transformer.from_crs(
                    4326, src.crs, always_xy=True
                )
            tr = cache[src.crs]
            l, b, r, u = src.bounds
            lon, lat = tr.transform((l + r) * 0.5, (b + u) * 0.5, direction="INVERSE")
            idx = np.array(grid.query_ball_point([lon, lat], 0.26), dtype=int)
            if not len(idx):
                continue
            X, Y = tr.transform(x[idx], y[idx])
            idx = idx[(X >= l - 40) & (X <= r + 40) & (Y >= b - 50) & (Y <= u + 50)]
            if not len(idx):
                continue
            # One local affine per ~50 m bin, checked against the surveyed cell centres.
            X, Y = tr.transform(x[idx], y[idx])
            ux, uy = tr.transform(x[idx] + 1 / P, y[idx])
            vx, vy = tr.transform(x[idx], y[idx] + 1 / P)
            xp = (
                X[:, None]
                + (ux - X)[:, None] * (xx.ravel() * P)
                + (vx - X)[:, None] * (yy.ravel() * P)
            )
            yp = (
                Y[:, None]
                + (uy - Y)[:, None] * (xx.ravel() * P)
                + (vy - Y)[:, None] * (yy.ravel() * P)
            )
            i, j = ~src.transform * (xp.ravel(), yp.ravel())
            i = np.floor(i).astype(int)
            j = np.floor(j).astype(int)
            nx = (src.width + 255) // 256
            ok = (i >= 0) & (j >= 0) & (i < src.width) & (j < src.height)
            block = np.where(ok, (j // 256) * nx + i // 256, len(offset))
            valid = np.zeros(len(offset) + 1, bool)
            for a, b in received:
                valid[:-1] |= (offset >= a) & (offset + sizes - 1 <= b)
            js = np.where(valid[block])[0]
            js = js[np.argsort(block[js])]
            h = np.full(i.shape, -32768, "<i2")
            if not js.size:
                continue
            for ids in np.split(js, np.flatnonzero(np.diff(block[js])) + 1):
                q = block[ids[0]]
                x0 = (q % nx) * 256
                y0 = (q // nx) * 256
                a = src.read(1, window=((y0, y0 + 256), (x0, x0 + 256)))[
                    j[ids] - y0, i[ids] - x0
                ]
                good = (a >= -5) & (a < 1500) & (a != src.nodata)
                h[ids[good]] = np.rint(a[good] * 10)
            h = h.reshape(-1, 221)
            for v in np.where((h != -32768).any(axis=1))[0]:
                key = int(cellidx[idx[v]])
                if key not in result:
                    result[key] = h[v].copy()
                else:
                    np.copyto(result[key], h[v], where=h[v] != -32768)
    print(
        "LiDAR",
        len(logs),
        len(result),
        "patches",
        sum(np.sum(t != -32768) for t in result.values()),
        flush=True,
    )
    return result


def pack(use):
    core = sh.from_wkb(Path("core.wkb").read_bytes())
    mask = rasterize(
        [(core, 1)],
        out_shape=(Y * S + 1, X * S + 1),
        dtype="uint8",
        transform=Affine(1 / P, 0, -75 - 0.5 / P, 0, 1 / P, 45 - 0.5 / P),
    )
    nd.maximum_filter(mask, 5, output=mask)
    iy = J[:, None, None] * S + np.arange(S + 1)[None, :, None]
    ix = I[:, None, None] * S + np.arange(S + 1)[None, None, :]
    main = mask[iy, ix] > 0
    del mask, core
    print("marine")
    B = np.load("bank.npy")
    Z = np.load("z.npy")
    vec = np.load("vectors.npz")
    ends = vec["ends"]
    re = vec["edges"]
    seg = vec["seg"]
    # Blend the regional DEM back into the planetary relief before leaving the mapped band.
    iy = J[:, None, None] * S + np.arange(S + 1)[None, :, None]
    ix = I[:, None, None] * S + np.arange(S + 1)[None, None, :]
    fy, fx = np.broadcast_arrays(iy.astype("f") / S - 0.5, ix.astype("f") / S - 0.5)
    D = nd.map_coordinates(dist, [fy, fx], order=1, mode="nearest")
    del fy, fx
    alpha = np.clip((4.7 - D) / 2.4, 0, 1)
    alpha = alpha * alpha * (3 - 2 * alpha)
    del D
    # Sea level applies to the tidal reach only. Use CDEM water elevations upstream.

    marine = main & (ix / P - 75 > -71.18)
    Z = np.clip(Z, 0, 2000)
    # Estimate the waterline at banks from nearby measured wet samples, never from the height of a cliff.
    level = np.zeros_like(Z)
    water = np.memmap("temp.level", mode="w+", shape=(Y * S + 1, X * S + 1), dtype="i2")
    water[:] = 30000
    water[iy, ix] = np.where(B > 0, np.rint(Z * 10), 30000)
    for j in range(0, Y, 20):
        where = (J >= j) & (J < j + 20)
        if not where.any():
            continue
        a = max(0, j * S - 8)
        tmp = nd.minimum_filter(water[a : (j + 20) * S + 10], 7)
        v = tmp[iy[where] - a, ix[where]]
        level[where] = np.where(v == 30000, Z[where] * 10, v)
    del water
    level = np.where(marine, 0, level)
    nodes = np.zeros(Z.shape, dtype="<i2,<i2,<i2,u1,u1")
    for k, v in enumerate((Z * 10, B, level, alpha * 255, marine)):
        nodes["f" + str(k)] = np.rint(v)
    del v, level, marine, alpha, Z, main, B
    cells = np.where(np.diff(ends & 0x7FFFFFFF, prepend=0) > 0)[0]
    print("bins", len(cells), flush=True)
    np.save("nodes", nodes)
    extra = lidar(cells) if use else {}
    with open("estuary.tmp", "wb") as f:
        f.write(struct.pack("<8s4I", b"OASRIV01", nt, len(seg), len(re), len(extra)))
        (J * X + I).astype("<u4").tofile(f)
        nodes.tofile(f)
        ends.tofile(f)
        seg.tofile(f)
        re.tofile(f)
        np.array(sorted(extra), "<u4").tofile(f)
        for i in sorted(extra):
            extra[i].tofile(f)
    os.replace("estuary.tmp", "estuary.bin")


if __name__ == "__main__":
    import sys

    pack("--lidar" in sys.argv)
