"""Compile one local WorldCover window and optional georeferenced soundings."""
import argparse
from pathlib import Path
import struct
import numpy as np
from osgeo import gdal

gdal.UseExceptions()
bodies = 'open river wetland lake deep-lake sea ocean'.split()
beds = 'native sand mud gravel rock peat'.split()


def build(a):
    w, s, e, n = a.bounds
    if not (-180 <= w < e <= 180 and -90 <= s < n <= 90):
        raise ValueError('Use a single WGS84 box. Split at the date line.')
    width, height = a.size
    if min(width, height) < 1 or width * height > 4096**2:
        raise ValueError('Split the survey into smaller tiles.')

    def band(path):
        source = gdal.Open(str(path))
        if source.RasterCount != 1 or not source.GetProjection():
            raise ValueError('Expected one georeferenced band')
        ds = gdal.Warp('', source, format='MEM', dstSRS='EPSG:4326',
                       outputBounds=a.bounds, width=width, height=height,
                       outputType=gdal.GDT_Float32, resampleAlg='near', dstNodata=0)
        return ds.ReadAsArray()

    cover = band(a.worldcover)
    pixels = np.zeros((height, width), dtype='<u4')
    wet = np.isin(cover, [90, 95])
    water = cover == 80
    if not (water | wet).any():
        raise ValueError('No WorldCover open water or wetland in this window')
    pixels[water] = bodies.index(a.body)+1
    pixels[wet] = bodies.index('wetland')+1
    if a.depth:
        d = band(a.depth)
        use = (water | wet) & np.isfinite(d) & (d > 0)
        if (d[use] > 16777.215).any():
            raise ValueError('Depth out of range, expected metres positive down')
        pixels[use] |= np.maximum(1, np.rint(d[use].astype('f8')*1000)).astype('<u4') << 8
    if a.bed:
        labels = band(a.bed)
        if not np.isin(labels, np.arange(len(beds))).all():
            raise ValueError('Invalid substrate code')
        pixels[water | wet] |= labels[water | wet].astype('<u4') << 4
    a.output.parent.mkdir(parents=True, exist_ok=True)
    a.output.write_bytes(struct.pack('<4sII4d', b'OWT1', width, height, w, s, e, n)+pixels.tobytes())


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('worldcover', type=Path)
    p.add_argument('output', type=Path)
    p.add_argument('--bounds', nargs=4, required=True, type=float, metavar=('W','S','E','N'))
    p.add_argument('--size', nargs=2, required=True, type=int, metavar=('WIDTH','HEIGHT'))
    p.add_argument('--body', choices=bodies, default='open')
    p.add_argument('--depth', type=Path, help='Positive water depth in metres')
    p.add_argument('--bed', type=Path, help='Integer substrate codes 0..5 in order: '+', '.join(beds))
    build(p.parse_args())
