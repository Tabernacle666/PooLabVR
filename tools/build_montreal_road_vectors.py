"""OSM centerlines -> metric road segments; derived from the existing Montreal extract."""
import argparse,math,struct
from osgeo import ogr,gdal
p=argparse.ArgumentParser();p.add_argument('pbf');p.add_argument('output');a=p.parse_args()
phi=math.radians(45.51);lam=math.radians(-73.65);R=6371000.
types={'motorway':0,'motorway_link':1,'trunk':0,'trunk_link':1,'primary':2,'primary_link':1,'secondary':3,'secondary_link':1,'tertiary':4,'tertiary_link':1,'residential':5,'unclassified':5,'living_street':5}
def enu(lon,lat):
    p=math.radians(lat);d=math.radians(lon)-lam
    return R*math.cos(p)*math.sin(d),R*(math.cos(phi)*math.sin(p)-math.sin(phi)*math.cos(p)*math.cos(d))
gdal.UseExceptions()
src=gdal.OpenEx(a.pbf,gdal.OF_VECTOR,open_options=['INTERLEAVED_READING=YES'])
segments=[]
while True:
    f,layer,*_=src.GetNextFeature()
    if f is None:break
    if layer.GetName()!='lines':continue
    kind=types.get(f.GetField('highway'));g=f.GetGeometryRef()
    if kind is None or g is None:continue
    e=g.GetEnvelope()
    if e[1]<-74.06 or e[0]>-73.37 or e[3]<45.34 or e[2]>45.8:continue
    line=ogr.Geometry(ogr.wkbLineString)
    for lon,lat,*_ in g.GetPoints():line.AddPoint_2D(*enu(lon,lat))
    line=line.Simplify(.65)
    if line is None:continue
    points=line.GetPoints()
    for (x,z),(u,v) in zip(points,points[1:]):
        # No giant axis-aligned mask pixels; true width is set in the renderer.
        if max(x,u)<-30000 or min(x,u)>20000 or max(z,v)<-16000 or min(z,v)>26000:continue
        start,end=(round(x*4),round(z*4)),(round(u*4),round(v*4))
        if start==end:continue
        segments.append((*start,*end,kind))
with open(a.output,'wb') as f:
    f.write(struct.pack('<8sI',b'OASVEC1\0',len(segments)))
    for seg in segments:f.write(struct.pack('<4iB',*seg))
print(len(segments),'road segments')
