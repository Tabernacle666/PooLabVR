"""Build a local ENU road-mask from a BBBike Montreal OpenStreetMap extract."""
import argparse, math, struct
from osgeo import ogr, gdal
import numpy as np
p=argparse.ArgumentParser(); p.add_argument('pbf');p.add_argument('output');a=p.parse_args()
W=H=4096; LEFT=-30000.; RIGHT=20000.; SOUTH=-16000.; NORTH=26000.
phi=math.radians(45.51); lam=math.radians(-73.65); R=6371000.
def enu(lon,lat):
    p=math.radians(lat);d=math.radians(lon)-lam
    return R*math.cos(p)*math.sin(d), R*(math.cos(phi)*math.sin(p)-math.sin(phi)*math.cos(p)*math.cos(d))
gdal.UseExceptions()
src=gdal.OpenEx(a.pbf,gdal.OF_VECTOR,open_options=['INTERLEAVED_READING=YES'])
roads=ogr.GetDriverByName('Memory').CreateDataSource('roads');layer=roads.CreateLayer('roads',geom_type=ogr.wkbLineString)
allowed={'motorway','motorway_link','trunk','trunk_link','primary','primary_link','secondary','secondary_link','tertiary','tertiary_link','residential','unclassified','living_street','service'}
count=0
while True:
    f,src_layer,*_=src.GetNextFeature()
    if f is None:break
    if src_layer.GetName()!='lines':continue
    if f.GetField('highway') not in allowed:continue
    geo=f.GetGeometryRef()
    if geo is None:continue
    pts=geo.GetPoints()
    if not pts:continue
    env=geo.GetEnvelope()
    if env[1]<-74.06 or env[0]>-73.37 or env[3]<45.34 or env[2]>45.8:continue
    line=ogr.Geometry(ogr.wkbLineString)
    for lon,lat,*_ in pts:line.AddPoint_2D(*enu(lon,lat))
    ff=ogr.Feature(layer.GetLayerDefn());ff.SetGeometry(line);layer.CreateFeature(ff);count+=1
out=gdal.GetDriverByName('MEM').Create('',W,H,1,gdal.GDT_Byte)
# local positive Z is north; first image row is SOUTH to match UV.v.
out.SetGeoTransform((LEFT,(RIGHT-LEFT)/W,0,SOUTH,0,(NORTH-SOUTH)/H))
gdal.RasterizeLayer(out,[1],layer,burn_values=[255],options=['ALL_TOUCHED=TRUE'])
r=out.ReadAsArray().ravel()
with open(a.output,'wb') as f:
    f.write(struct.pack('<8sII4d',b'OASRD2\0\0',W,H,LEFT,SOUTH,RIGHT,NORTH))
    f.write(np.packbits(r!=0,bitorder='little').tobytes())
print('roads',count,'covered pixels',np.count_nonzero(r),'size',W,H)
