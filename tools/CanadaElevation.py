"""Sample NRCan CDEM (Open Government Licence – Canada) along the NRN.
NTS 1:250,000, NAD83 geographic GeoTIFFs, GeoBase 7f245e4d-76c2-4caa-951a-45d1d2051333.
"""
import collections
import concurrent.futures
import math
import struct
import time
import urllib.request
import zipfile

def sheet(x,y):
    col,row=int((-x-48)//2),int(y-40)
    return f'{col//4*10+row//4:03d}'+'ABCDHGFEIJKLPONM'[(row%4)*4+col%4]

def fetch(folder,name):
    path=folder/(name+'.zip')
    if path.exists() and zipfile.is_zipfile(path): return path
    url=f'https://ftp.maps.canada.ca/pub/nrcan_rncan/elevation/cdem_mnec/{name[:3]}/cdem_dem_{name}_tif.zip'
    print('CDEM',name,flush=True)
    for attempt in range(4):
        try:
            tmp=path.with_suffix('.part')
            with urllib.request.urlopen(url,timeout=180) as stream,tmp.open('wb') as out:
                while chunk:=stream.read(1024*1024): out.write(chunk)
            if not zipfile.is_zipfile(tmp): raise ValueError(url)
            tmp.replace(path)
            return path
        except (OSError,ValueError):
            if attempt==3: raise
            time.sleep(2**attempt)

def sample(path,queries,result):
    with zipfile.ZipFile(path) as z:
        data=z.read(next(n for n in z.namelist() if n.lower().endswith('.tif')))
    if data[:4]!=b'II*\0': raise ValueError('Unexpected CDEM byte order')
    base=struct.unpack_from('<I',data,4)[0]
    count=struct.unpack_from('<H',data,base)[0]
    tags={k:v for k,_,_,v in struct.iter_unpack('<HHII',data[base+2:base+2+12*count])}
    if tags[259]!=1 or tags[278]<1 or tags[277]!=1: raise ValueError('Unexpected CDEM strips: '+str(path))
    fmt={(16,2):'<h',(32,3):'<f'}[tags[258],tags[339]]
    size=struct.calcsize(fmt)
    cols,rows=tags[256],tags[257]
    stride=tags[278]
    strips=struct.unpack_from("<%dI"%math.ceil(rows/stride),data,tags[273])
    offsets=[strips[i//stride]+i%stride*cols*size for i in range(rows)]
    dx,dy,_=struct.unpack_from('<3d',data,tags[33550])
    _,_,_,west,north,_=struct.unpack_from('<6d',data,tags[33922])
    for i,x,y in queries:
        u,v=(x-west)/dx-.5,(north-y)/dy-.5
        if not (-1<=u<=cols and -1<=v<=rows): raise ValueError(f'Bad NTS coverage {path}: {x},{y}')
        a,b=max(0,min(cols-2,int(u))),max(0,min(rows-2,int(v)))
        u,v=max(0,min(1,u-a)),max(0,min(1,v-b))
        top=struct.unpack_from(fmt[0]+'2'+fmt[1],data,offsets[b]+a*size)
        bottom=struct.unpack_from(fmt[0]+'2'+fmt[1],data,offsets[b+1]+a*size)
        if min(*top,*bottom)<-200 or max(*top,*bottom)>6000: continue
        result[i]=(1-v)*((1-u)*top[0]+u*top[1])+v*((1-u)*bottom[0]+u*bottom[1])

def profile(folder,coords):
    folder.mkdir(exist_ok=True)
    groups=collections.defaultdict(list)
    for i,(lon,lat) in enumerate(coords):
        x,y=lon/1e7,lat/1e7
        groups[sheet(x,y)].append((i,x,y))
    with concurrent.futures.ThreadPoolExecutor(3) as pool:
        paths=list(pool.map(lambda n:fetch(folder,n),groups))
    result=[-32767.]*len(coords)
    for path,queries in zip(paths,groups.values()):
        sample(path,queries,result)
    missing=result.count(-32767.)
    if missing>len(coords)*.01: raise ValueError('Missing CDEM coverage')
    print(f'CDEM: {len(paths)} sheets, {len(coords)-missing} samples, {missing} atlas fallbacks',flush=True)
    return result
