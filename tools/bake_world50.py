"""Bake all available GLO-30 land tiles and WorldCover, outside the game."""
import hashlib, math, os, re, struct, sys, time, zlib, json
from pathlib import Path
import numpy as np
import requests
from requests.adapters import HTTPAdapter
from urllib3.util.retry import Retry
from bake_visit_sources import sample_grid, cover_labels, step

catalogue='https://copernicus-dem-30m.s3.amazonaws.com/tileList.txt'
magic=b'OASW50Z2'
record=struct.Struct('<8shhIIhHIQ')
entry=struct.Struct('<IHHI')
footer=struct.Struct('<8sIQ')
block=128
def report(**kwargs):
    print(json.dumps(kwargs),flush=True)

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
            # The HTTP adapter retries connection failures. A broken stream after
            # headers also needs a fresh GET. Never encode a truncated TIFF.
            retry=self.session.get_adapter(url).max_retries
            while True:
                try:
                    with self.session.get(url,timeout=120,stream=True) as r:
                        if r.status_code==404 and kind=='cover':
                            self.files[kind]=(url,None)
                            break
                        r.raise_for_status()
                        if r.status_code!=200:raise ValueError('Incomplete raster '+url)
                        buf=bytearray()
                        for chunk in r.iter_content(1<<20):
                            buf.extend(chunk)
                            report(source=kind,received=len(buf),expected=int(r.headers.get('Content-Length',0)),chunk=len(chunk))
                        self.files[kind]=(url,buf)
                        break
                except (requests.exceptions.ChunkedEncodingError,requests.ConnectionError,requests.Timeout) as exc:
                    retry=retry.increment(method='GET',url=url,error=exc)
                    report(retrying=kind)
                    retry.sleep()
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

def deflate(data):
    # RFC 1951 as required by nvCOMP. Integrity belongs to the block index.
    stream=zlib.compressobj(wbits=-15)
    return stream.compress(data)+stream.flush()

def pack(lat,lon,data,peak):
    w,h=dimensions(lat)
    labels=np.frombuffer(data,'u1',w*h).reshape(h,w)
    heights=np.frombuffer(data,'<i2',w*h,w*h).reshape(h,w)
    index=bytearray()
    body=bytearray()
    for y in range(0,h,block):
        for x in range(0,w,block):
            z=heights[y:y+block,x:x+block]
            diff=z.copy()
            diff[:,1:]-=z[:,:-1]
            a=deflate(diff.tobytes())
            b=deflate(labels[y:y+block,x:x+block].tobytes())
            index.extend(entry.pack(len(body),len(a),len(b),zlib.crc32(a+b)))
            body.extend(a)
            body.extend(b)
    payload=index+body
    digest=int.from_bytes(hashlib.sha256(payload).digest()[:8],'little')
    return record.pack(magic,lat,lon,w,h,peak,block,len(payload),digest)+payload

def existing(f,tiles):
    done=set()
    end=f.seek(0,os.SEEK_END)
    f.seek(0)
    while f.tell()<end:
        pos=f.tell()
        header=f.read(record.size)
        if len(header)!=record.size:break
        tag,lat,lon,w,h,_,side,length,digest=record.unpack(header)
        if tag!=magic or side!=block or (lat,lon) not in tiles or dimensions(lat)!=(w,h) or (lat,lon) in done:
            raise ValueError(f'Invalid world50 record at {pos}')
        if f.tell()+length>end:break
        if int.from_bytes(hashlib.sha256(f.read(length)).digest()[:8],'little')!=digest:
            raise ValueError(f'Corrupt world50 record at {pos}')
        done.add((lat,lon))
        report(verified=len(done),total=len(tiles))
    else:
        return done
    f.truncate(pos)
    f.seek(pos)
    return done

def run(dest):
    sources=Sources()
    r=sources.session.get(catalogue,timeout=120)
    r.raise_for_status()
    tiles={tile_id(k.strip()) for k in r.text.splitlines() if k.strip()}
    if not tiles:raise ValueError('Empty DEM catalogue')
    with dest.open('a+b') as f:
        done=existing(f,tiles)
        pending=sorted(tiles-done,key=lambda t:(t[0]//3,t[1]//3,t))
        raw=sum(3*math.prod(dimensions(lat))+record.size for lat,lon in tiles)
        processed=sum(3*math.prod(dimensions(lat))+record.size for lat,lon in done)
        start=time.monotonic()
        initial=processed
        def progress():
            elapsed=time.monotonic()-start
            report(done=len(done),total=len(tiles),output=f.tell(),raw=raw,processed=processed,
                   eta=elapsed*(raw-processed)/(processed-initial) if processed>initial else None)
        progress()
        for lat,lon in pending:
            report(tile=[lat,lon])
            data,peak=bake(lat,lon,sources.read)
            report(packing=True)
            f.write(pack(lat,lon,data,peak))
            f.flush()
            os.fsync(f.fileno())
            processed+=len(data)+record.size
            done.add((lat,lon))
            progress()
        f.write(footer.pack(b'W50READY',len(done),f.tell()))
        f.flush()
        os.fsync(f.fileno())

if __name__=='__main__':
    run(Path(sys.argv[1]))
