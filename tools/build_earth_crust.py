"""Offline Earth refinements. Run with the source directory and output directory."""
import shutil
import sys
import struct
from pathlib import Path
import numpy as np
from scipy import ndimage as ndi
from osgeo import gdal, ogr

gdal.UseExceptions()
ogr.UseExceptions()
src, out = (Path(x).resolve() for x in sys.argv[1:])
out.mkdir(exist_ok=True)
W,H = 21600,10800

def archive(name):
    return '/vsizip/'+str(src/(name+'.zip'))

def burn(name, attr=None, y=0, rows=H, factor=1):
    data=ogr.Open(archive(name))
    layer=data.GetLayer()
    image=gdal.GetDriverByName('MEM').Create('',W*factor,rows*factor,1,gdal.GDT_Byte)
    d=1/(60*factor)
    image.SetGeoTransform((-180,d,0,90-y/60,0,-d))
    image.SetProjection(layer.GetSpatialRef().ExportToWkt())
    options=[]
    if attr: options=['ATTRIBUTE='+attr]
    if factor!=1:
        layer.SetAttributeFilter("featurecla='River'")
        layer.SetSpatialFilterRect(-180,90-(y+rows)/60,180,90-y/60)
        options=['ALL_TOUCHED=TRUE']
    gdal.RasterizeLayer(image,[1],layer,burn_values=[1],options=options)
    return image.ReadAsArray()

def surface():
    land=burn('land')|burn('minor_islands')
    lake=burn('lakes')
    b=burn('eco','BIOME_NUM')
    b[land==0]=0
    b[lake!=0]=16
    del lake
    # Fill holes only on land. The cyclic halo avoids a seam at 180 degrees.
    missing=(land!=0)&(b==0)
    for i in range(12):
        prev=missing.sum()
        if not prev: break
        for axis,offset in ((0,1),(0,-1),(1,1),(1,-1)):
            n=np.roll(b,offset,axis)
            if axis==0:n[0 if offset>0 else -1]=0
            take=missing&(n>0)&(n<16)
            b[take]=n[take]
            missing[take]=False
        if prev==missing.sum(): break
    print('Unclassified island cells',missing.sum(),flush=True)
    # No neighbouring habitat on isolated islets. Bare mineral soil.
    b[missing]=10
    del missing,land
    dem=gdal.Open(str(src/'relief.tif'))
    assert (dem.RasterXSize,dem.RasterYSize)==(W,H)
    z=np.rint(dem.ReadAsArray()).astype('<i2')
    assert z.min()>-12000 and z.max()<9100
    lat=90-(np.arange(H)[:,None]+.5)/60
    lon=-180+(np.arange(W)+.5)/60
    b[(b!=0)&(b!=16)&((lat<-60)|(z>4500)|((lat>61)&(lat<84)&(lon>-74)&(lon<-10)&(z>1000)))]=15
    # Bathymetric means of wet samples only. Never average the neighbouring mountains in.
    def blocks(v):
        return v.reshape(H//12,12,W//12,12).sum(axis=(1,3),dtype=np.int64)
    wet=(b==0)&(z<0)
    n=blocks(wet)
    depth=blocks(np.where(wet,-z,0))/np.maximum(n,1)
    np.where(n,np.maximum(1,np.rint(depth/10)),0).astype('<u2').tofile(out/'depth')
    del wet
    z[b==0]=0
    np.maximum(z,0,out=z)
    coast=ndi.minimum_filter(b,size=3,mode=('nearest','wrap'))==0
    coast &= (b!=0)&(b!=16)
    bank=(ndi.maximum_filter(b,size=3,mode=('nearest','wrap'))==16)&(b!=16)&(b!=0)
    grade=ndi.maximum_filter(z,size=3,mode=('nearest','wrap'))-ndi.minimum_filter(z,size=3,mode=('nearest','wrap'))
    # Keep native elevation around both shores and the most rugged slopes.
    # Interior zero codes request interpolation of the existing 3' DEM.
    fine=ndi.maximum_filter(coast|bank,size=3,mode=('nearest','wrap'))|(grade>=950)
    fine &= b!=0
    print('Fine elevations',fine.sum(),flush=True)
    np.where(fine,1+z//4,0).astype('<u2').tofile(out/'heights')
    # Regional rock depth is an estimate in cm, missing in oceans and polar areas.
    rock=gdal.Warp('',str(src/'bed.tif'),format='MEM',outputBounds=(-180,-90,180,90),
                   width=7200,height=3600,resampleAlg='near',dstNodata=-32768).ReadAsArray()
    np.where(rock>=0,1+np.rint(np.log1p(np.maximum(rock,0))*20),0).astype('u1').tofile(out/'rock')
    # Broad substrate hypotheses. Preserve ice, mangroves and floodplain mud.
    dry=(b>0)&(b<14)&(b!=9)
    shallow=(rock>=0)&(rock<=100)
    shallow=shallow.repeat(3,axis=0).repeat(3,axis=1)
    beach=dry&coast&(grade<35)&(b!=11)
    scree=dry&((coast&(grade>=150))|(bank&(grade>=300))|(shallow&(grade>=450)))
    cliff=dry&((coast&(grade>=430))|(shallow&(grade>=900)))
    b[beach]|=32
    b[scree]=64|(b[scree]&31)
    b[cliff]=96|(b[cliff]&31)
    print('beach scree cliff',beach.sum(),(scree&~cliff).sum(),cliff.sum(),flush=True)
    b.tofile(out/'base')

def rivers():
    # One 8x8 water mask for each intersected dry 1' cell. No opaque water
    # painted across the whole coarse cell. Axis only, widths are estimates.
    b=np.fromfile(out/'base','u1').reshape(H,W)
    with (out/'streams').open('wb') as f:
        for y in range(0,H,150):
            a=burn('rivers_lake_centerlines',y=y,rows=150,factor=8)
            r,c=np.nonzero(a)
            del a
            ids,idx=np.unique((r//8)*W+c//8,return_inverse=True)
            masks=np.zeros(len(ids),dtype='<u8')
            np.bitwise_or.at(masks,idx,np.uint64(1)<<((r%8)*8+c%8).astype(np.uint64))
            ids+=y*W
            original=b.flat[ids]&31
            keep=(original>0)&(original<15)
            b.flat[ids[keep]]|=128
            masks[keep].tofile(f)
    b.tofile(out/'zones')
    print('River cells',np.count_nonzero(b&128),flush=True)

surface()
rivers()

climate=gdal.Open(archive('climate')+'/Beck_KG_V1_present_0p083.tif').ReadAsArray()
lith=gdal.Open(archive('lith')+'/glim_wgs84_0point5deg.txt.asc').ReadAsArray()
assert lith.shape==(360,720) and climate.shape==(2160,4320)
np.where(lith<0,0,lith).astype('u1').tofile(out/'lith')
climate.astype('u1').tofile(out/'climate')
with (out/'crust.bin').open('wb') as f:
    f.write(struct.pack('<8sIII',b'OASCR01',W,H,(out/'streams').stat().st_size//8))
    for name in ('zones','heights','streams','depth','rock','climate','lith'):
        with (out/name).open('rb') as data:
            shutil.copyfileobj(data,f)
