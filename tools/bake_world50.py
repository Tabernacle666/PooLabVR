"""Bake all available GLO-30 land tiles and WorldCover, outside the game."""
import hashlib, math, os, re, struct, sys, shutil
from pathlib import Path
import numpy as np
import requests
from requests.adapters import HTTPAdapter
from urllib3.util.retry import Retry
from bake_visit_sources import sample_grid, cover_labels, step

catalogue='https://copernicus-dem-30m.s3.amazonaws.com/tileList.txt'
magic=b'OASW50V1'
record=struct.Struct('<8shhIIh2xQ')
rows=math.ceil(math.pi*6371000/180/step)

def tile_id(key):
    m=re.fullmatch(r'Copernicus_DSM_COG_10_([NS])(\d+)_00_([EW])(\d+)_00_DEM',key)
    if not m:raise ValueError(key)
    a,b,c,d=m.groups()
    return (int(b) if a=='N' else -int(b),int(d) if c=='E' else -int(d))

def dimensions(lat):
    # Densest parallel in this degree band. Longitude wraps at the date line.
    angle=math.radians(max(lat,-lat-1))
    return math.ceil(math.pi*6371000/180*math.cos(angle)/step),rows

def grid(lat,lon):
    w,h=dimensions(lat)
    return lon+(np.arange(w)+.5)/w,lat+1-(np.arange(h)+.5)/h

class Sources:
    # Nine adjacent one-degree DEMs share one three-degree WorldCover raster.
    def __init__(self):
        self.session=requests.Session()
        self.session.mount('https://',HTTPAdapter(max_retries=Retry(backoff_factor=1,status_forcelist=(429,500,502,503,504))))
        self.files={}
    def read(self,url,start,size):
        kind='dem' if 'copernicus-dem-' in url else 'cover'
        if kind not in self.files or self.files[kind][0]!=url:
            r=self.session.get(url,timeout=120)
            if r.status_code==404 and kind=='cover':
                self.files[kind]=(url,None)
            else:
                r.raise_for_status()
                if r.status_code!=200:raise ValueError('Incomplete raster '+url)
                self.files[kind]=(url,r.content)
        data=self.files[kind][1]
        if data is None:return None
        if start and start+size>len(data):raise ValueError('Truncated raster '+url)
        return data[start:start+size]

def bake(lat,lon,read):
    x,y=grid(lat,lon)
    dem=sample_grid(x,y,'dem',read)
    cover=sample_grid(x,y,'cover',read)
    if not np.isfinite(dem).all() or dem.min()<=-32768 or dem.max()>32767:
        raise ValueError(f'Invalid DEM {lat} {lon}')
    z=np.rint(dem).astype('<i2')
    return cover_labels(cover).tobytes()+z.tobytes(),int(z.max())

def existing(f):
    done=set()
    end=f.seek(0,os.SEEK_END)
    f.seek(0)
    while f.tell()<end:
        pos=f.tell()
        header=f.read(record.size)
        if len(header)!=record.size:
            f.truncate(pos);break
        tag,lat,lon,w,h,_,_=record.unpack(header)
        if tag!=magic or dimensions(lat)!=(w,h) or (lat,lon) in done:
            raise ValueError(f'Invalid world50 record at {pos}')
        if f.tell()+3*w*h>end:
            f.truncate(pos);break
        f.seek(3*w*h,os.SEEK_CUR)
        done.add((lat,lon))
    f.seek(0,os.SEEK_END)
    return done

def append(f,lat,lon,data,peak):
    w,h=dimensions(lat)
    if len(data)!=3*w*h:raise ValueError('Inconsistent chart')
    digest=int.from_bytes(hashlib.sha256(data).digest()[:8],'little')
    f.write(record.pack(magic,lat,lon,w,h,peak,digest))
    f.write(data)
    f.flush()
    os.fsync(f.fileno())

def main():
    dest=Path(os.getenv('OASIS_WORLD50',str(Path(os.environ.get('LOCALAPPDATA',Path.home()))/'OASIS'/'world50.bin')))
    dest.parent.mkdir(parents=True,exist_ok=True)
    sources=Sources()
    r=sources.session.get(catalogue,timeout=120)
    r.raise_for_status()
    tiles={tile_id(k.strip()) for k in r.text.splitlines() if k.strip()}
    if not tiles:raise ValueError('Empty DEM catalogue')
    errors=[]
    with dest.open('a+b') as f:
        done=existing(f)
        pending=sorted(tiles-done,key=lambda t:(t[0]//3,t[1]//3,t))
        required=sum(3*math.prod(dimensions(lat))+record.size for lat,lon in pending)
        print(dest,flush=True)
        print(f'{len(pending)} / {len(tiles)} cartes restantes, {required:,} octets à écrire',flush=True)
        if shutil.disk_usage(dest.parent).free<required:
            raise SystemExit('Espace insuffisant pour le catalogue complet. Choisir un autre disque avec OASIS_WORLD50.')
        for lat,lon in pending:
            try:
                data,peak=bake(lat,lon,sources.read)
            except (requests.RequestException,ValueError) as exc:
                errors.append((lat,lon))
                print(lat,lon,exc,file=sys.stderr,flush=True)
                continue
            append(f,lat,lon,data,peak)
            done.add((lat,lon))
            print(f'{len(done)}/{len(tiles)} {lat:+} {lon:+}',flush=True)
    if errors:raise SystemExit(f'Relancer pour reprendre les {len(errors)} cartes en erreur.')

if __name__=='__main__':main()
