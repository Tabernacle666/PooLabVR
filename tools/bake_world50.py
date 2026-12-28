"""Compile a world atlas. Raw downloads live only in the active and upcoming
WorldCover footprints. Only the consumer writes, in complete compressed tiles.
"""
import ctypes as ct
import tempfile, shutil, hashlib, itertools, json, math, os, re, struct, sys, threading, time, zlib
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path

catalogue='https://copernicus-dem-30m.s3.amazonaws.com/tileList.txt'
magic=b'OASW50Z3'
legacy=b'OASW50Z2'
record=struct.Struct('<8shhIIhHIQ')
entry=struct.Struct('<IHHI')
footer=struct.Struct('<8sIQ')
block=128
step=50
rows=math.ceil(math.pi*6371000/180/step)
output_lock=threading.Lock()

def report(**kwargs):
    with output_lock:
        print(json.dumps(kwargs),flush=True)

def tile_id(key):
    m=re.fullmatch(r'Copernicus_DSM_COG_10_([NS])(\d+)_00_([EW])(\d+)_00_DEM',key)
    if not m:raise ValueError(key)
    a,b,c,d=m.groups()
    return (int(b) if a=='N' else -int(b),int(d) if c=='E' else -int(d))

def dimensions(lat):
    angle=math.radians(max(lat,-lat-1))
    return math.ceil(math.pi*6371000/180*math.cos(angle)/step),rows

def grid(lat,lon):
    import numpy as np
    w,h=dimensions(lat)
    return lon+(np.arange(w)+.5)/w,lat+1-(np.arange(h)+.5)/h

class Sources:
    def __init__(self):
        self.local=threading.local()
    def session(self):
        if not hasattr(self.local,'session'):
            import requests
            from requests.adapters import HTTPAdapter
            from urllib3.util.retry import Retry
            s=requests.Session()
            s.mount('https://',HTTPAdapter(max_retries=Retry(backoff_factor=1,status_forcelist=(429,500,502,503,504))))
            self.local.session=s
        return self.local.session
    def fetch(self,url,kind):
        import requests
        session=self.session()
        retry=session.get_adapter(url).max_retries
        while True:
            try:
                with session.get(url,timeout=120,stream=True) as r:
                    if r.status_code==404 and kind=='cover':return None
                    r.raise_for_status()
                    if r.status_code!=200:raise ValueError('Incomplete raster '+url)
                    buf=bytearray()
                    for chunk in r.iter_content(1<<20):
                        buf.extend(chunk)
                        report(source=kind,chunk=len(chunk))
                    return buf
            except (requests.exceptions.ChunkedEncodingError,requests.ConnectionError,requests.Timeout) as exc:
                retry=retry.increment(method='GET',url=url,error=exc)
                report(retrying=kind)
                retry.sleep()

def bake(lat,lon,read):
    import numpy as np
    from bake_visit_sources import sample_grid,cover_labels,step as visit_step
    if step!=visit_step:raise ValueError('World / visit grid mismatch')
    x,y=grid(lat,lon)
    dem=sample_grid(x,y,'dem',read)
    cover=sample_grid(x,y,'cover',read)
    if not np.isfinite(dem).all() or dem.min()<=-32768 or dem.max()>32767:
        raise ValueError(f'Invalid DEM {lat} {lon}')
    z=np.rint(dem).astype('<i2')
    return cover_labels(cover).tobytes()+z.tobytes(),int(z.max())

def downloads(tiles,sources):
    from bake_visit_sources import source
    # One 3-degree WorldCover file supplies up to nine 1-degree elevation maps.
    # Submit one footprint ahead. Backpressure comes from the single writer.
    group=lambda t:(t[0]//3,t[1]//3)
    groups=iter((key,list(batch)) for key,batch in itertools.groupby(sorted(tiles,key=lambda t:(group(t),t)),group))
    def submit(pool):
        pair=next(groups,None)
        if not pair:return None
        (y,x),coords=pair
        url=source('cover',3*y,3*x)
        cover=pool.submit(sources.fetch,url,'cover')
        dem={}
        for t in coords:
            u=source('dem',*t)
            dem[pool.submit(sources.fetch,u,'dem')]=(t,u)
        return url,cover,dem
    def consume(batch):
        url,cover,dem=batch
        cover_data=cover.result()
        for task in as_completed(tuple(dem)):
            coord,u=dem.pop(task)
            raster=task.result()
            def read(name,start,size):
                if name==url:data=cover_data
                elif name==u:data=raster
                else:raise ValueError('Unexpected source '+name)
                if data is None:return None
                if start and start+size>len(data):raise ValueError('Truncated raster '+name)
                return data[start:start+size]
            report(tile=coord,sampling=True)
            data,peak=bake(*coord,read)
            del raster,task
            yield coord,data,peak
    with ThreadPoolExecutor(max_workers=1+3*3) as pool:
        batch=submit(pool)
        while batch:
            ahead=submit(pool)
            yield from consume(batch)
            batch=ahead

class Encoder:
    def __init__(self,dll):
        self.pack=ct.CDLL(str(dll.resolve())).PackWorld50
        self.pack.argtypes=[ct.c_char_p,ct.c_size_t,ct.c_int,ct.c_uint,ct.c_uint,
                            ct.c_void_p,ct.c_size_t,ct.c_char_p,ct.c_size_t]
        self.pack.restype=ct.c_size_t
        self.buffer=None
    def __call__(self,w,h,data,convert):
        blocks=math.ceil(w/block)*math.ceil(h/block)
        # Upper bound from two uint16 lengths and the transient mode/size table.
        capacity=blocks*(2*65535+5)
        if self.buffer is None or len(self.buffer)<capacity:self.buffer=ct.create_string_buffer(capacity)
        error=ct.create_string_buffer(1024)
        size=self.pack(data,len(data),convert,w,h,self.buffer,capacity,error,len(error))
        if not size:raise RuntimeError(error.value.decode('utf8','replace'))
        return memoryview(self.buffer).cast('B')[:size]

def pack(lat,lon,data,peak,encoder,convert=False):
    w,h=dimensions(lat)
    blocks=math.ceil(w/block)*math.ceil(h/block)
    streams=encoder(w,h,data,convert)
    index=bytearray(entry.size*blocks)
    body=bytearray()
    cursor=5*blocks
    for i in range(blocks):
        a,b,tag=struct.unpack_from('<HHB',streams,i*5)
        if not a or not b or tag>>3>16 or cursor+a+b>len(streams):
            raise ValueError('Invalid CUDA block')
        off=len(body)
        body.append(tag)
        body.extend(streams[cursor:cursor+a+b])
        entry.pack_into(index,i*entry.size,off,a+1,b,zlib.crc32(memoryview(body)[off:]))
        cursor+=a+b
    if cursor!=len(streams):raise ValueError('Invalid CUDA tile size')
    index.extend(body)
    digest=int.from_bytes(hashlib.sha256(index).digest()[:8],'little')
    return record.pack(magic,lat,lon,w,h,peak,block,len(index),digest)+index

def scan(f,version,complete=False):
    # A partial file may end mid-record or during its footer.
    offsets={}
    end=f.seek(0,os.SEEK_END)
    if complete:
        f.seek(-footer.size,2)
        tag,count,length=footer.unpack(f.read(footer.size))
        if tag!=b'W50READY' or length+footer.size!=end or not count:raise ValueError('Invalid Z2 footer')
        end=length
    f.seek(0)
    while f.tell()<end:
        pos=f.tell()
        if end-pos<record.size:break
        tag,lat,lon,w,h,peak,side,length,digest=record.unpack(f.read(record.size))
        if tag!=version or side!=block or not -90<=lat<90 or not -180<=lon<180 or dimensions(lat)!=(w,h) or (lat,lon) in offsets:
            raise ValueError(f'Invalid World50 record at {pos}')
        if f.tell()+length>end:break
        offsets[lat,lon]=(f.tell(),length,digest,peak)
        if version==magic:
            checked_read(f,length,digest)
            report(verified=len(offsets))
        else:f.seek(length,1)
    else:
        if complete and count!=len(offsets):raise ValueError('Incomplete Z2 catalogue')
        return offsets
    if complete:raise ValueError('Truncated Z2 archive')
    if version==magic:
        # A process can die in the middle of the last write. Never truncate
        # any verified record. Preserve even the torn bytes before recovery.
        f.seek(pos)
        with tempfile.NamedTemporaryFile(dir=Path(f.name).parent,prefix='world50.tail-',delete=False) as saved:
            shutil.copyfileobj(f,saved)
            saved.flush()
            os.fsync(saved.fileno())
        f.truncate(pos)
        f.seek(pos)
    return offsets

def checked_read(f,length,digest):
    payload=f.read(length)
    if len(payload)!=length or int.from_bytes(hashlib.sha256(payload).digest()[:8],'little')!=digest:
        raise ValueError(f'Corrupt World50 record in {f.name}')
    return payload

def run(dest,encoder,old=None,full=False):
    sources=Sources()
    offsets={}
    if old:
        with old.open('rb') as src:offsets=scan(src,legacy,full)
    if full:tiles=set(offsets)
    else:
        r=sources.session().get(catalogue,timeout=120)
        r.raise_for_status()
        tiles={tile_id(k.strip()) for k in r.text.splitlines() if k.strip()}
    if not tiles:raise ValueError('Empty DEM catalogue')
    with dest.open('a+b') as f:
        done=set(scan(f,magic))
        if not done<=tiles:raise ValueError('World50 partial catalogue mismatch')
        def rawsize(t):return 3*math.prod(dimensions(t[0]))+record.size
        raw=sum(map(rawsize,tiles))
        processed=initial=sum(map(rawsize,done))
        start=time.monotonic()
        def progress():
            elapsed=time.monotonic()-start
            report(done=len(done),total=len(tiles),output=f.tell(),raw=raw,processed=processed,
                   eta=elapsed*(raw-processed)/(processed-initial) if processed>initial else None)
        def write(t,data,peak,convert):
            nonlocal processed
            report(tile=t,packing=True,convert=convert)
            blob=pack(*t,data,peak,encoder,convert)
            f.write(blob)
            f.flush()
            os.fsync(f.fileno())
            processed+=rawsize(t)
            done.add(t)
            progress()
        progress()
        if old:
            with old.open('rb') as src:
                for t,(pos,length,digest,peak) in offsets.items():
                    if t not in tiles or t in done:continue
                    src.seek(pos)
                    write(t,checked_read(src,length,digest),peak,True)
        if tiles-done:
            # One sampled tile may overlap compression and fsync. The producer
            # never queues a second tile until the writer consumes this one.
            with ThreadPoolExecutor(max_workers=1) as sampler:
                items=downloads(tiles-done,sources)
                future=sampler.submit(next,items,None)
                while (item:=future.result()) is not None:
                    future=sampler.submit(next,items,None)
                    write(*item,False)
        if done!=tiles:raise ValueError('Missing World50 tiles')
        f.write(footer.pack(b'W50READY',len(done),f.tell()))
        f.flush()
        os.fsync(f.fileno())

if __name__=='__main__':
    import msvcrt
    dest=Path(sys.argv[1])
    # A lost progress window may leave this process alive briefly. It must
    # never overlap the next resumed writer, even if the old pipe is gone.
    with (dest.parent/'tiles.lock').open('a+b') as lock:
        lock.seek(0)
        msvcrt.locking(lock.fileno(),msvcrt.LK_NBLCK,1)
        run(dest,Encoder(Path(sys.argv[2])),Path(sys.argv[3]) if len(sys.argv)>3 else None,len(sys.argv)>4)
