"""Offline Montreal data compiler: actual OSM island/park polygons and NRCan HRDEM DTM."""
import argparse, math, struct
from pathlib import Path
from osgeo import ogr,gdal
import numpy as np
from scipy.ndimage import distance_transform_edt
p=argparse.ArgumentParser()
p.add_argument('--island-wkt',type=Path,required=True);p.add_argument('--park-wkt',type=Path,required=True)
p.add_argument('--dtm',type=Path,required=True);p.add_argument('--output',type=Path,required=True)
a=p.parse_args();a.output.mkdir(exist_ok=True,parents=True)
gdal.UseExceptions()
# ENU plane used by the existing OASIS road atlas. 5 m cells for the shore bands.
W,H=10000,8400; left,south,right,north=-30000.,-16000.,20000.,26000.
R=6371000.;phi,lam=math.radians(45.51),math.radians(-73.65)
def enu(g):
 if g.GetGeometryCount():
  for i in range(g.GetGeometryCount()):enu(g.GetGeometryRef(i))
 else:
  for i,(lon,lat,*_) in enumerate(g.GetPoints()):
   q,d=math.radians(lat),math.radians(lon)-lam
   g.SetPoint_2D(i,R*math.cos(q)*math.sin(d),R*(math.cos(phi)*math.sin(q)-math.sin(phi)*math.cos(q)*math.cos(d)))
 return g
def raster(path):
 g=enu(ogr.CreateGeometryFromWkt(path.read_text()))
 src=ogr.GetDriverByName('Memory').CreateDataSource('source');l=src.CreateLayer('area',geom_type=g.GetGeometryType())
 f=ogr.Feature(l.GetLayerDefn());f.SetGeometry(g);l.CreateFeature(f)
 out=gdal.GetDriverByName('MEM').Create('',W,H,1,gdal.GDT_Byte)
 out.SetGeoTransform((left,5.,0.,south,0.,5.))
 gdal.RasterizeLayer(out,[1],l,burn_values=[1])
 return out.ReadAsArray()!=0
island=raster(a.island_wkt);park=raster(a.park_wkt)
# Island cells: 1 fatal, 2 forgiving, 3 sand, 4 ordinary. 5 = adjacent exterior.
# Park membership is bit 3. Distances are measured in metres, from the
# center of each cell to the vector-raster boundary (error about half a cell).
inside=distance_transform_edt(island,sampling=(5.,5.))-2.5
zone=np.zeros((H,W),np.uint8)
zone[island]=np.clip((np.maximum(inside[island],0.)//50).astype(np.uint8)+1,1,4)
del inside
outside=distance_transform_edt(~island,sampling=(5.,5.))-2.5
zone[(~island)&(outside<120.)]=5;del outside
zone[park&island]|=8
with (a.output/'montreal_land.rows').open('wb') as f:
 f.write(struct.pack('<8sII4d',b'OASMTL1\0',W,H,left,south,right,north))
 for row in zone:
  ends=np.r_[np.flatnonzero(row[1:]!=row[:-1])+1,W]
  starts=np.r_[0,ends[:-1]]
  f.write(struct.pack('<H',len(ends)))
  for end,start in zip(ends,starts):f.write(struct.pack('<HB',int(end),int(row[start])))
print('shore bands km2',[(i,float(np.count_nonzero((zone&7)==i))*25/1e6) for i in range(1,5)],'park km2',np.count_nonzero(zone&8)*25/1e6,flush=True)
# Actual bare earth; 20-23 m samples, not a 1 m scene or a synthetic volcano.
w,h=2400,1800;bounds=(-74.03,45.37,-73.42,45.74)
ds=gdal.Warp('',str(a.dtm),format='MEM',dstSRS='EPSG:4326',outputBounds=bounds,width=w,height=h,
 resampleAlg='bilinear',dstNodata=-32768,outputType=gdal.GDT_Float32)
z=ds.ReadAsArray();z=np.where(np.isfinite(z)&(z>-100)&(z<1000),np.rint(z),-32768).astype('<i2')
with (a.output/'montreal_dtm.geo').open('wb') as f:
 f.write(struct.pack('<8sII4d',b'OASDEM1\0',w,h,*bounds));f.write(z.tobytes())
print('terrain valid',np.count_nonzero(z!=-32768),'height range',z[z!=-32768].min(),z.max(),flush=True)
