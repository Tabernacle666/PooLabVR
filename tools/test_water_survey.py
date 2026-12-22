"""Offline integration fixture. No generated survey enters the shipped atlas."""
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import subprocess
import sys
from osgeo import gdal, osr
import numpy as np
from build_water_survey import build

with TemporaryDirectory() as stage:
    root = Path(stage)
    for p in Path(sys.argv[1]).iterdir():
        if p.is_file():
            (root / p.name).symlink_to(p.resolve())
    ref = osr.SpatialReference()
    ref.ImportFromEPSG(4326)
    for i, kind in enumerate(['river', 'deep-lake', 'sea', 'lake', 'ocean']):
        x = 15+i*.01
        def raster(name, row):
            path = root / (name+'.tif')
            ds = gdal.GetDriverByName('GTiff').Create(str(path), 5, 2, 1, gdal.GDT_Float32)
            ds.SetProjection(ref.ExportToWkt())
            ds.SetGeoTransform([x, .001, 0, 24.002, 0, -.001])
            ds.GetRasterBand(1).WriteArray(np.array([row,[0]*5],dtype='f4'))
            ds = None
            return path

        args = SimpleNamespace(bounds=(x,24,x+.005,24.002), size=(5,2),body=kind,
                               worldcover=raster('cover',[80,80,90,95,10]),
                               depth=raster('depth',[.093,61.123,0,.15,240]),
                               bed=raster('bed',[1,0,0,0,0]),
                               output=root / 'water' / (kind+'.owt'))
        build(args)
    subprocess.run([sys.argv[2], root],check=True)
