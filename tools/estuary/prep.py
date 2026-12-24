from affine import Affine
from rasterio.features import rasterize
from scipy.ndimage import distance_transform_edt

from shore_sources import np, read, sh

# Cells are globally anchored. Only cells close to the St Lawrence system
# are included, not a strip along any road.
west, south = -75, 45
X, Y = 600, 360


def tr(g):
    return Affine(g, 0, west, 0, g, south)


def readMain():
    parts = []
    for i in [1, 2, 3]:
        z = np.load("021000%d.npz" % i, allow_pickle=True)
        p = sh.from_wkb(z["poly"])
        parts.extend(sh.get_parts(sh.make_valid(p[sh.area(p) > 0.00002])))
    return sh.union_all([v for v in parts if v.geom_type == "Polygon"], grid_size=1e-7)


def main():
    core = readMain()
    print("core", sh.get_num_coordinates(core), flush=True)
    inside = rasterize(
        [(core.boundary, 1)], out_shape=(Y, X), transform=tr(1 / 60), all_touched=True
    )
    # Don't follow the artificial end of the Gulf work unit.
    inside[:, int(9.38 * 60) :] = 0
    dist = distance_transform_edt(~inside.astype(bool), sampling=[1.853, 1.22])
    # Include the former shore too. Otherwise an inlet generalized as open
    # sea can survive behind the new shore, well inland beyond the blend.
    from scipy.ndimage import binary_propagation

    old = np.fromfile("old.raw", np.uint8).reshape(Y, X) == 1
    survey = rasterize(
        [(core, 1)], out_shape=(Y, X), transform=tr(1 / 60), dtype="uint8"
    )
    extension = binary_propagation(
        old & (dist == 0), mask=old & (dist < 12) & (survey == 0)
    )
    dist = distance_transform_edt(
        ~(inside.astype(bool) | extension), sampling=[1.853, 1.22]
    )
    zone = dist < 5.8
    np.save("dist", dist)
    print("cells", zone.sum(), "boundary", inside.sum(), flush=True)
    from rasterio.features import shapes

    mask = sh.union_all(
        [
            sh.from_geojson(__import__("json").dumps(g))
            for g, v in shapes(zone.astype("uint8"), mask=zone, transform=tr(1 / 60))
        ]
    )
    sh.prepare(mask)
    pieces = []
    for row in open("units"):
        name, *bb = row.split()
        bb = sh.box(*map(float, bb))
        if not sh.intersects(mask, bb):
            continue
        if name.startswith("0210"):
            p = sh.from_wkb(np.load(name + ".npz", allow_pickle=True)["poly"])
        else:
            p = read(name, "NHN_HD_WATERBODY_2", sh.intersection(bb, mask).bounds)
        p = p[sh.intersects(mask, p)]
        p = p[sh.area(p) > 0]
        pieces.extend(p)
    print("pieces", len(pieces), sh.get_num_coordinates(pieces).sum(), flush=True)
    # Clip long tributaries a little outside the active tiles.
    chunks = []
    for part in np.array_split(pieces, 60):
        p = sh.get_parts(sh.make_valid(part))
        p = p[sh.get_type_id(p) == 3]
        chunks.append(sh.union_all(p, grid_size=1e-7))
    allwater = sh.union_all(chunks, grid_size=1e-7)
    print("water", sh.get_num_coordinates(allwater), flush=True)
    open("water.wkb", "wb").write(sh.to_wkb(allwater))
    open("core.wkb", "wb").write(sh.to_wkb(core))


if __name__ == "__main__":
    main()
