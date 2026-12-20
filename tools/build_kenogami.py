"""Offline compiler. Inputs and licences in assets/earth/Kenogami.md."""
from pathlib import Path
import argparse, json, io, tarfile, struct
import numpy as np
import shapely as sh
import geopandas as gp
import rasterio as rio
from rasterio.features import rasterize
from rasterio.warp import reproject, Resampling
from scipy.ndimage import gaussian_filter, distance_transform_edt

p=argparse.ArgumentParser()
p.add_argument('source',type=Path,help='GRHQ region 06 FGDB and Copernicus DSM GeoTIFFs')
p.add_argument('survey',type=Path,help='extracted Kenogami-GeoJSON')
p.add_argument('output',type=Path)
args=p.parse_args()
# Local metre approximation shared with Kenogami.h. The ellipsoid projection
# is only for measuring widths. Geographic vertices keep their lat/lon.
west,south=-72.10,48.27
sx,sy=74000.,111200.
W,H=1056,352
dx=64
nx,ny=W*3+1,H*3+1
def metric(g):
    return sh.transform(g,lambda q:(q-[west,south])*[sx,sy])
def window(step):
    return rio.Affine(step,0,0,0,step,0)
def layer(name):
    df=gp.read_file(args.survey/(name+'.geojson'))
    return df.assign(geometry=metric(df.geometry.array))
def mask(g):
    return rasterize([(g,1)],(H,W),transform=window(dx),dtype='uint8')
dem=np.zeros((ny,nx),dtype='float32')
step=dx/3
for file in sorted(args.source.glob('*.tif')):
    if not (file.name in ['h072.tif','h073.tif'] or file.name.startswith('Copernicus_DSM_COG_10_N48_00_W07')):continue
    with rio.open(file) as src:
        reproject(rio.band(src,1),dem,dst_crs='EPSG:4326',init_dest_nodata=False,
                  dst_transform=rio.Affine(step/sx,0,west-step/(2*sx),0,step/sy,south-step/(2*sy)),
                  resampling=Resampling.bilinear)
assert dem.min()>0 and dem.max()<1500,(dem.min(),dem.max())
dem=gaussian_filter(dem,.75)
frame=sh.box(-128,-128,W*dx+128,H*dx+128)
water=[]
for db in sorted(args.source.glob('GRHQ_06*.gdb')):
    layername='RH_S'
    if layername not in gp.list_layers(db).name.values:continue
    from pyproj import Transformer
    bounds=Transformer.from_crs(4326,32198,always_xy=True).transform_bounds(-72.11,48.26,-71.17,48.49)
    df=gp.read_file(db,layer=layername,bbox=bounds,columns=['TOPONYME','TYPECE']).to_crs(4326)
    for r in df.itertuples():
        if r.TYPECE not in (10,21,23):continue
        g=sh.intersection(metric(sh.force_2d(r.geometry)),frame)
        if not g.is_empty:water.append((g,r.TOPONYME,r.TYPECE))
# Use one hydrostatic level for each lake. Larger lakes take priority.
water.sort(key=lambda r:r[0].area)
levels=np.zeros_like(dem)
for g,name,kind in water:
    if kind==10:continue
    x,y,X,Y=g.bounds
    left,bottom=max(0,int(x/step)),max(0,int(y/step))
    sl=np.s_[bottom:max(0,int(Y/step)+2),left:max(0,int(X/step)+2)]
    if not levels[sl].size:continue
    inside=rasterize([(g,1)],levels[sl].shape,transform=window(step)*rio.Affine.translation(left-.5,bottom-.5),dtype='uint8')>0
    if not inside.any():continue
    level=np.median(dem[sl][inside])
    if name=='Lac Kénogami':print(name,g.area,level);level=161.
    levels[sl][inside]=level
dist,ij=distance_transform_edt(levels==0,return_indices=True)
weight=np.clip((dist*step-24)/65,0,1)
dem=dem*weight+levels[tuple(ij)]*(1-weight)
# Grade the small sand launch into the reservoir. No floating pad.
yy,xx=np.ogrid[:ny,:nx]
rr=np.hypot(xx*step-(-71.55620-west)*sx,yy*step-(48.36047-south)*sy)
t=np.clip((rr-100)/90,0,1)
dem=161+(dem-161)*t*t*(3-2*t)
del ij,dist,levels
segs=[]
def add(g,kind,radius=0,tolerance=.5):
    for part in sh.get_parts(sh.simplify(g,tolerance)):
        xy=sh.get_coordinates(part)
        for (x,y),(X,Y) in zip(xy,xy[1:]):
            if (x,y)!=(X,Y):segs.append((x,y,X,Y,radius,kind))
def polygon(g,bit):
    # Exactly the same float vertices for parity tests and occupancy seeds.
    g=sh.transform(g,lambda q:q.astype('float32').astype('float64'))
    add(g.boundary,bit,tolerance=0)
    return mask(g)*bit
flags=polygon(sh.simplify(sh.union_all([r[0] for r in water]),.35),1)
wet=layer('humides')
flags|=polygon(sh.simplify(sh.union_all(wet.geometry.values),2.),2)
streams=layer('reseau')
for r in streams.itertuples():
    if r.type_grhq==10 and r.fonction==1:
        # Width is inferred. Intermittent channels are wet beds at base flow.
        add(r.geometry,3 if r.perennite=='P' else 4,1.+.75*max(0,r.ordre-1))
axes=layer('axes_osm')
for r in axes.itertuples():
    add(r.geometry,5 if r.kV==735 else 6,32 if r.kV==735 else 12)
# Continuous trail geometry independent of the 10 m cover raster.
site = json.loads((Path(__file__).resolve().parents[1]/'assets/earth/kenogami-sites.json').read_text())['D']
loop = site['loop']
if not (loop[0] == loop[-1] == site['entry'][-1] == site['connector'][0]
        and site['entry'][0] in site['launch'] and site['connector'][-1] in site['launch']):
    raise ValueError('Disconnected MX loop or trail junction')
# The connector follows part of the loop. Store a shared edge only once.
trail_edges = set()
for route in ('launch', 'entry', 'connector', 'loop'):
    for a,b in zip(site[route], site[route][1:]):
        edge = frozenset((tuple(a), tuple(b)))
        if edge not in trail_edges:
            add(metric(sh.LineString([a,b])), 7, site['width_m']/2, tolerance=0)
            trail_edges.add(edge)
segments=np.array(segs,dtype='f4')
print('hydrography',len(water),'edges',len(segs),'elevation',dem.min(),dem.max())
data=b'KENO0001'+struct.pack('<I',len(segs))+np.round(dem*10).astype('<i2').tobytes()+flags.tobytes()+segments.astype('<f4').tobytes()
with tarfile.open(args.output,'w:xz',preset=5) as tar:
    rec=tarfile.TarInfo('kenogami.bin');rec.size=len(data);tar.addfile(rec,io.BytesIO(data))
