"""Offline sampling of Copernicus DEM GLO-30 and ESA WorldCover 2021 v200.
Run from repo root. Requires requests numpy scipy tifffile imagecodecs.
No network or Python dependencies in the game.
"""
import re, io, math, requests, tifffile, numpy as np, time, threading, os
from concurrent.futures import ThreadPoolExecutor
from scipy.ndimage import map_coordinates
from pathlib import Path


cache=Path(os.environ.get("VISIT_CACHE","visit-cache"))
if __name__=="__main__":cache.mkdir(exist_ok=True)
sites=re.findall(r'\{L"[^"]*","([^"]*)","[^"]*",([-.\d]+),([-.\d]+),([\d.]+)\}',(Path(__file__).resolve().parents[1]/"src/core/EarthDestinations.h").read_text(encoding="utf8"))
sites=[(name.replace(" ","_"),float(lat),float(lon),float(width)) for name,lat,lon,width in sites]
step=50 # PlanetSurface::Step
reach=7000 # PlanetSurface::Stock
parent=math.pi*6371000/180/60 # 1 minute
def grid(site):
    name,lat,lon,width=site
    n=math.ceil((max(reach,width)+parent)/step)
    d=step*180/(6371000*math.pi)
    return lon+np.arange(-n,n+1)*d/math.cos(math.radians(lat)),lat-np.arange(-n,n+1)*d

local=threading.local()
def fetch(url,offset,count):
    path=cache/(url.split("/")[-1]+f".{offset}.{count}")
    if path.exists() and path.stat().st_size==count:return path.read_bytes()
    if not hasattr(local,'web'):local.web=requests.Session()
    for i in range(4):
        try:
            r=local.web.get(url,headers={'Range':f'bytes={offset}-{offset+count-1}'},timeout=45)
            if r.status_code==404:return None
            r.raise_for_status()
            if len(r.content)!=count or not r.headers.get('Content-Range','').startswith(f'bytes {offset}-'):raise ValueError((url,r.status_code,len(r.content)))
            temp=path.with_suffix(f'.{threading.get_ident()}.part')
            temp.write_bytes(r.content);temp.replace(path)
            return r.content
        except Exception:
            if i==3:raise
            time.sleep(2**i)
def source(kind,lat,lon):
    a=('N' if lat>=0 else 'S')+f'{abs(lat):02d}'
    b=('E' if lon>=0 else 'W')+f'{abs(lon):03d}'
    if kind=='dem':
        key=f'Copernicus_DSM_COG_10_{a}_00_{b}_00_DEM'
        return f'https://copernicus-dem-30m.s3.amazonaws.com/{key}/{key}.tif'
    return f'https://esa-worldcover.s3.eu-central-1.amazonaws.com/v200/2021/map/ESA_WorldCover_10m_2021_v200_{a}{b}_Map.tif'
def sampled_path(site,kind):
    name,lat,lon,width=site
    return cache/f'{name}.{lat}.{lon}.{width}.{step}.{reach}.{kind}.npy'
def sample(site,kind):
    name=site[0]
    out=sampled_path(site,kind)
    if out.exists():return
    dest=sample_grid(*grid(site),kind,fetch)
    np.save(out,dest)
    print(name,kind,np.isfinite(dest).mean(),int(np.count_nonzero(dest)),flush=True)

def sample_grid(X,Y,kind,fetch):
    dem=kind=='dem'
    size=1 if dem else 3
    dest=np.full((len(Y),len(X)),np.nan if dem else 0,dtype='float32' if dem else 'uint8')
    for lat in np.unique(np.floor(Y/size).astype(int)*size):
        for lon in np.unique(np.floor(X/size).astype(int)*size):
            url=source(kind,lat,lon)
            header=fetch(url,0,65536)
            if not header:continue
            f=tifffile.TiffFile(io.BytesIO(header))
            p=f.pages[0]
            west,north=f.pages[0].tags['ModelTiepointTag'].value[3:5]
            assert math.isclose(west,lon) and math.isclose(north,lat+size)
            rows=np.flatnonzero((Y>=lat)&(Y<lat+size))
            cols=np.flatnonzero((X>=lon)&(X<lon+size))
            # GLO-30 uses pixel-is-point. WorldCover is pixel-is-area.
            x=(X[cols]-west)*p.shape[1]/size-(0 if dem else .5)
            y=(north-Y[rows])*p.shape[0]/size-(0 if dem else .5)
            t=p.tilewidth
            assert t==p.tilelength
            x0,x1=max(0,int(x.min())//t),min(math.ceil(p.shape[1]/t),math.ceil((x.max()+1)/t))
            y0,y1=max(0,int(y.min())//t),min(math.ceil(p.shape[0]/t),math.ceil((y.max()+1)/t))
            block=np.zeros(((y1-y0)*t,(x1-x0)*t),dest.dtype)
            for j in range(y0,y1):
                for i in range(x0,x1):
                    idx=j*math.ceil(p.shape[1]/t)+i
                    n=p.databytecounts[idx]
                    if not n:continue
                    data=fetch(url,p.dataoffsets[idx],n)
                    block[(j-y0)*t:(j+1-y0)*t,(i-x0)*t:(i+1-x0)*t]=p.decode(data,idx)[0].squeeze()
            coords=np.meshgrid(y.clip(0,p.shape[0]-1)-y0*t,x.clip(0,p.shape[1]-1)-x0*t,indexing='ij')
            dest[np.ix_(rows,cols)]=map_coordinates(block,coords,order=int(dem),mode='nearest')
    return dest
def run(args):
    sample(*args)
if __name__=='__main__':
    assert sites and len({s[0] for s in sites})==len(sites)
    with ThreadPoolExecutor(16) as workers:
        list(workers.map(run,[(s,k) for s in sites for k in ('dem','cover')]))

def cover_labels(cover):
    labels=np.zeros_like(cover)
    for i,c in enumerate([10,20,30,40,50,60,70,80,90,95,100],1):labels[cover==c]=i
    return labels

def pack():
    import struct,hashlib,lzma
    from io import BytesIO
    charts_used=sites
    stream=BytesIO()
    stream.write(struct.pack('<8sI',b'OASVIS1',len(charts_used)))
    index=['chart,samples,west,south,east,north,dem_min_m,dem_max_m,cover_percent,sha256']
    for chart in charts_used:
        name=chart[0]
        x,y=grid(chart)
        dem=np.load(sampled_path(chart,'dem'))
        cover=np.load(sampled_path(chart,'cover'))
        assert dem.shape==cover.shape==(len(y),len(x))
        # One site width in every direction, with at least one parent cell
        # of full accuracy followed by one parent cell of transition.
        # Include the full south rim to river transect at Yavapai.
        footprint=chart[3]
        if name=='GRAND_CANYON':
            footprint=max(footprint,6371000*math.radians(max(abs(chart[1]-36.0653),
                abs(chart[2]+112.118)*math.cos(math.radians(chart[1]))))+step)
        radius=math.ceil((max(footprint,parent)+parent)/step)
        pad=len(x)//2-radius
        if pad>0:
            x=x[pad:-pad];y=y[pad:-pad]
            dem=dem[pad:-pad,pad:-pad];cover=cover[pad:-pad,pad:-pad]
        assert np.all(cover[np.isnan(dem)]==80)
        z=np.rint(np.nan_to_num(dem)).astype('<i2')
        assert z.min()>-1000 and z.max()<10000
        # Keep categorical observations separate. Zero denotes inheritance.
        labels=cover_labels(cover)
        dx=(x[-1]-x[0])/(len(x)-1)
        dy=(y[0]-y[-1])/(len(y)-1)
        bbox=x[0]-dx/2,y[-1]-dy/2,x[-1]+dx/2,y[0]+dy/2
        assert bbox[0]>-180 and bbox[2]<180
        # Keep the coarse labels over the height transition ring.
        edge=np.minimum(np.arange(len(y)),np.arange(len(y))[::-1])+.5
        labels[np.minimum.outer(edge,edge)*step<parent]=0
        raw=struct.pack('<II4d',len(x),len(y),*bbox)+labels.tobytes()+z.tobytes()
        stream.write(raw)
        index.append(','.join(map(str,[name,z.size,*bbox,z.min(),z.max(),round(100*np.count_nonzero(cover)/cover.size,2),hashlib.sha256(raw).hexdigest()])))
    out=Path('assets/earth/visits')
    out.mkdir(exist_ok=True)
    (out/'index.csv').write_text('\n'.join(index)+'\n')
    archive=BytesIO()
    import tarfile
    with tarfile.open(fileobj=archive,mode='w') as tar:
        info=tarfile.TarInfo('visits.bin')
        info.size=stream.tell()
        stream.seek(0)
        tar.addfile(info,stream)
    (cache/'visits.bin').write_bytes(stream.getvalue())
    packed=lzma.compress(archive.getvalue(),preset=6)
    chunk=768*1024
    for p in out.glob('visits.tar.xz.*'):p.unlink()
    for n in range(0,len(packed),chunk):
        (out/f'visits.tar.xz.{n//chunk:03}').write_bytes(packed[n:n+chunk])
    print(len(charts_used),len(packed))

if __name__=='__main__':pack()
