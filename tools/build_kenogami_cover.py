"""Offline 2026 summer palette. See assets/earth/Kenogami.md for input names."""
import argparse
from pathlib import Path
import io
import json
from shapely.geometry import Polygon
import tarfile

import geopandas as gp
import numpy as np
import rasterio as rio
from rasterio.features import rasterize
from rasterio.warp import reproject, Resampling
from scipy import ndimage as nd

# South-up, same conversion as Kenogami.h. One byte per 10 m cell.
H, W = 1334, 4440
transform = rio.Affine(1/7400, 0, -72.08, 0, 1/11120, 48.32)
groups = ['PAT', 'BAH BPA BPH BSA', 'CNL', 'FBA FOC FOI FSU', 'APA APS',
          'OPA OPB OPS', 'MFE MFO MGR MSF', 'SOS SOY', 'PTA',
          'CAM CHE CHF CHH CMA FP1 FRA FRM GOU LRT OIV', 'CHA CML ENV LIN QUI SAA SAR',
          'JAC PNC', 'PNA']
crop = {code: i for i, codes in enumerate(groups, 1) for code in codes.split()}


def read(root, file, band=1):
    with rio.open(root / (file+'.tif')) as src:
        result = np.zeros((H, W), src.dtypes[band-1])
        reproject(rio.band(src, band), result, dst_crs='EPSG:4326',
                  dst_transform=transform, resampling=Resampling.nearest)
        return result


def grid(shapes, dtype='uint8'):
    return rasterize(shapes, (H, W), transform=transform, dtype=dtype)


def parcels(root):
    fields = gp.read_file(root/'fields.geojson').to_crs(4326).sort_values('IDPAR')
    # Never split a multi-crop declaration into invented sub-parcels.
    return fields, grid(((g, i) for i, g in enumerate(fields.geometry, 1)), 'uint16')


sites = json.loads((Path(__file__).resolve().parents[1]/'assets/earth/kenogami-sites.json').read_text())


def classify(root, crop_c=None):
    wc = np.maximum(read(root, 'wc072'), read(root, 'wc075'))
    if not wc.all():
        raise ValueError("WorldCover gap")
    nir, red = (read(root, f).astype('float32') for f in ('nir', 'red'))
    # The downloaded COGs are already harmonized (TCI red 100 = ~980 DN).
    # Reject a different encoding instead of applying the offset twice.

    rgb = np.stack([read(root, 'tci2', b) for b in (1, 2, 3)])
    if not 900 < np.median(red[rgb[0] == 100]) < 1050:
        raise ValueError("Check red and NIR radiometric offsets")
    vi = (nir-red)/np.maximum(nir+red, 1)
    luminance = rgb.mean(axis=0)
    valid = (nir > 0) & (red > 0) & (rgb.max(axis=0) > 0)
    cover = np.full((H, W), 20, 'uint8')
    cover[np.isin(wc, [20, 30, 40]) & valid] = 16
    # Canopy is a positive intersection. Exclude bright clearings, even
    # on historically treed land. Retain narrow connected hedgerows.
    forest = (wc == 10) & valid & (vi > .48) & (luminance < 86)
    forest &= nd.convolve(forest.astype('uint8'), np.ones((3, 3))) >= 3
    cover[forest] = 14
    bare = valid & (vi < .32) & (luminance > 108)
    cover[bare & (nd.uniform_filter(bare.astype('float32'), 3) > .44)] = 17
    cover[wc == 50] = 18

    fields, ids = parcels(root)
    sums = np.bincount(ids.ravel(), weights=vi.ravel(), minlength=len(fields)+1)
    means = sums[1:] / np.maximum(1, np.bincount(ids.ravel(), minlength=len(fields)+1)[1:])
    styles = [0]
    for r, mean in zip(fields.itertuples(), means):
        # Unknown productions get a whole-field tint, never a species.
        if r.CODPRO1 is None or r.PRCSUPPR1 <= 50:
            style = 21 if mean < .30 else 22 if mean > .60 else 13
        else:
            style = crop[r.CODPRO1]
        # Optional whole-field scenario only. Never edit the source declaration.
        if crop_c and r.IDPAR == sites['C']['parcel']:
            style = sites['C']['usual'][crop_c]
        styles.append(style)
    field = ids > 0
    cover[field] = np.asarray(styles, 'uint8')[ids[field]]

    # Ordered masks. Preserve agricultural, road and (at runtime) hydro priority.
    a = sites['A']
    local = grid([(Polygon(a['bare_sand']), 29), (Polygon(a['blasted_rock']), 28),
                  (Polygon(a['peat_cap']), 30), (Polygon(sites['B']['yard']), 31)])
    use = (local != 0) & ~field
    cover[use] = local[use]

    roads = gp.read_file(root/'roads.geojson').to_crs(3798)
    roads.geometry = roads.buffer(np.where(roads.ClsRte == 'Nationale', 10., 6.))
    cover[grid(roads.to_crs(4326).geometry).astype(bool)] = 19
    wood = cover == 14
    cover[wood & ~nd.binary_erosion(wood)] = 15
    return cover


def pack(cover, path):
    # Conservative distance to a categorical change, in cells. The top
    # three bits avoid extra vertex queries at runtime inside uniform areas.
    border = nd.maximum_filter(cover, 3) != nd.minimum_filter(cover, 3)
    border[[0, -1], :] = border[:, [0, -1]] = True
    dist = np.minimum(nd.distance_transform_cdt(~border, metric='chessboard'), 7)
    data = b'LAND0001' + (cover | (dist.astype('uint8') << 5)).tobytes()
    with tarfile.open(path, 'w:xz', preset=5) as tar:
        info = tarfile.TarInfo('kenogami-cover.bin')
        info.size = len(data)
        tar.addfile(info, io.BytesIO(data))


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('sources', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--crop-c', choices=sites['C']['usual'], help='Preview one usual crop on parcel C')
    args = parser.parse_args()
    land = classify(args.sources, args.crop_c)
    print('Cells by ID including surroundings', np.bincount(land.ravel()))
    pack(land, args.output)
