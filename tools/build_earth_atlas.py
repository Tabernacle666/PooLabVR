"""Offline atlas compiler. Requires GDAL and NumPy; runtime needs neither.
Inputs are unmodified Natural Earth 10m land/lakes, RESOLVE Ecoregions 2017,
and NOAA ETOPO 2022 60 arc-second surface relief. See assets/earth/README.md.
"""
import argparse
from pathlib import Path
import struct
from osgeo import gdal, ogr, osr
import numpy as np

gdal.UseExceptions()
W,H=7200,3600

def raster(path,bounds,width,height,attribute=None):
    src=ogr.Open(str(path)); lyr=src.GetLayer()
    out=gdal.GetDriverByName('MEM').Create('',width,height,1,gdal.GDT_Byte)
    west,south,east,north=bounds
    out.SetGeoTransform((west,(east-west)/width,0,north,0,-(north-south)/height))
    out.SetProjection(lyr.GetSpatialRef().ExportToWkt())
    if attribute: gdal.RasterizeLayer(out,[1],lyr,options=['ATTRIBUTE='+attribute])
    else: gdal.RasterizeLayer(out,[1],lyr,burn_values=[1])
    return out.ReadAsArray()

def relief(etopo,bounds,w,h):
    west,south,east,north=bounds
    ds=gdal.Translate('',str(etopo),format='MEM',projWin=[west,north,east,south],width=w,height=h,resampleAlg='bilinear',outputType=gdal.GDT_Int16)
    return ds.ReadAsArray().astype('<i2')

def region(args,name,bounds,w,h):
    land=raster(args.land,bounds,w,h); lakes=raster(args.lakes,bounds,w,h)
    biome=raster(args.ecoregions,bounds,w,h,'BIOME_NUM')
    z=relief(args.etopo,bounds,w,h)
    # Ecoregion class 1..14; supplement bare polar ice as class 15.
    biome[(land!=0)&(biome==0)]=8
    biome[(land!=0)&(z>4500)]=15
    lon=np.linspace(bounds[0],bounds[2],w,endpoint=False)+(bounds[2]-bounds[0])/(2*w)
    lat=np.linspace(bounds[3],bounds[1],h,endpoint=False)-(bounds[3]-bounds[1])/(2*h)
    biome[(land!=0)&(lat[:,None]<-60)]=15
    biome[(land!=0)&(lat[:,None]>61)&(lat[:,None]<84)&(lon[None,:]>-74)&(lon[None,:]<-10)&(z>1000)]=15
    biome[land==0]=0
    biome[lakes!=0]=16
    # Distinct real shore mask, signed distances computed on the runtime grid.
    # Sea surface is zero, lake surface uses ETOPO. Avoid negative dry coastal interpolation.
    z[biome==0]=0
    z[(biome!=0)&(biome!=16)]=np.maximum(z[(biome!=0)&(biome!=16)],0)
    z[biome==16]=np.maximum(z[biome==16],0)
    # Raw format is explicit, portable, fixed-width, no shader/runtime decoder dependencies.
    with (args.output/(name+'.geo')).open('wb') as f:
        f.write(struct.pack('<8sII4d',b'OASGEO1\0',w,h,*bounds)); f.write(biome.tobytes()); f.write(z.tobytes())
    print(name,w,h,'biome histogram',np.bincount(biome.ravel(),minlength=17).tolist())

if __name__=='__main__':
    p=argparse.ArgumentParser()
    for k in ('land','lakes','ecoregions','etopo','output'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True)
    region(a,'world',(-180,-90,180,90),W,H)
    region(a,'montreal',(-75,44.5,-72,46.5),1800,1200)
    region(a,'grand_canyon',(-115,35,-110,38),300,180)
    region(a,'alps',(4,43,17,49),780,360)
    region(a,'himalaya',(73,25,100,36),1620,660)
