"""OASIS road cook. Python standard library, no GIS install.
Contains information licensed under the Open Government Licence – Canada.
GeoBase NRN 3d282116-e556-400c-9306-ca1a3cada77f, provincial SHP editions.
"""
import collections
import concurrent.futures
import hashlib
import heapq
import math
import CanadaElevation
from pathlib import Path
import struct
import sys
import urllib.request
import zipfile

ROOT = 'https://ftp.maps.canada.ca/pub/nrcan_rncan/vector/geobase_nrn_rrn/'
PROVINCES = dict(qc=('138','40','417'), on=('417','17','17A'), mb=('1','100','101'),
                 sk=('1',), ab=('1',), bc=('1',))
CLASSES = [b'Freeway', b'Expressway / Highway', b'Arterial', b'Ramp', b'Collector']
BRIDGE, TUNNEL, FERRY, RAMP, MOTORWAY = 1, 2, 4, 8, 16
# NAD83 in decimal degrees. Integer keys keep source junction precision.
UNIT = 10_000_000
def key(x,y):
    return round(x*UNIT),round(y*UNIT)

def metres(a,b):
    return math.hypot((a[0]-b[0])*math.cos((a[1]+b[1])*math.pi/(360*UNIT)),a[1]-b[1])*(111194.927/UNIT)

def fetch(folder, p):
    dest = folder/(p+'.zip')
    if dest.is_file() and zipfile.is_zipfile(dest):
        return
    print('NRN download',p,flush=True)
    url = ROOT+f'{p}/nrn_rrn_{p}_shp_en.zip'
    tmp = dest.with_suffix('.part')
    for attempt in range(3):
        try:
            with urllib.request.urlopen(url,timeout=180) as response, tmp.open('wb') as out:
                while chunk:=response.read(1024*1024):
                    out.write(chunk)
            with zipfile.ZipFile(tmp) as z:
                if not any(n.upper().endswith('_ROADSEG.SHP') for n in z.namelist()):
                    raise ValueError('Missing ROADSEG: '+p)
            tmp.replace(dest)
            return
        except (OSError,zipfile.BadZipFile):
            if attempt==2: raise

# Intermediate per-province cache: two endpoints, attributes, original vertex array.
HEADER = struct.Struct('<iiiiBBBH8sII')
def extract(folder,p):
    fetch(folder,p)
    src = folder/(p+'.zip')
    dest = folder/(p+'.roads3')
    if dest.is_file() and dest.stat().st_mtime>=src.stat().st_mtime:
        return dest
    tmp = dest.with_suffix('.tmp')
    with zipfile.ZipFile(src) as z, tmp.open('wb') as out:
        for name in z.namelist():
            if not name.upper().endswith(('_ROADSEG.DBF','_FERRYSEG.DBF')): continue
            ferry = 'FERRYSEG' in name.upper()
            print('NRN',name,flush=True)
            if b'GEOGCS' not in z.read(name[:-3]+'prj'): raise ValueError(name)
            with z.open(name) as db, z.open(name[:-3]+'shp') as shp:
                n,h,r = struct.unpack_from('<IHH',db.read(32),4)
                fields = {}
                start = 1
                for _ in range((h-33)//32):
                    t = db.read(32)
                    fields[t[:11].rstrip(b'\0').decode()] = slice(start,start+t[16])
                    start += t[16]
                db.read(1)
                if struct.unpack_from('<i',shp.read(100),32)[0] not in (3,13,23): raise ValueError(name)
                for rec in range(n):
                    row = db.read(r)
                    rid,length = struct.unpack('>II',shp.read(8))
                    shape = shp.read(length*2)
                    if rid!=rec+1: raise ValueError('NRN row mismatch')
                    if row[:1]==b'*' or len(shape)<44: continue
                    x,y,X,Y,parts,count = struct.unpack_from('<ddddii',shape,4)
                    if y>52.6 or Y<44.9 or X< -124 or x> -66: continue
                    kind = row[fields['ROADCLASS']].strip()
                    rt = row[fields['RTNUMBER1']].strip()
                    if kind not in CLASSES and rt in (b'',b'None',b'Unknown') and not ferry: continue
                    if kind in (b'Rapid Transit',b'Winter',b'Service Lane',b'Resource / Recreation'): continue
                    level = CLASSES.index(kind) if kind in CLASSES else 5
                    def get(k):
                        return row[fields[k]].strip() if k in fields else b''
                    if get('PAVSTATUS')==b'Unpaved': continue
                    numbers=[rt]+[get('RTNUMBER'+str(j)) for j in range(2,6)]
                    preferred = next((s.encode() for s in PROVINCES[p] if s.encode() in numbers),None)
                    number=preferred or rt
                    roadnum=int(number) if number.isdigit() and int(number)<65536 else 0
                    direction={b'Same direction':1,b'Opposite direction':2}.get(get('TRAFFICDIR'),0)
                    structure=get('STRUCTTYPE')
                    flags = (FERRY if ferry else TUNNEL if b'Tunnel' in structure else BRIDGE if b'Bridge' in structure or b'Overpass' in structure else 0)
                    if level==3: flags|=RAMP
                    if level==0: flags|=MOTORWAY
                    exitno=get('EXITNBR')
                    if exitno in (b'0',b'None',b'Unknown',b'-1'): exitno=b''
                    lanes=max(1,min(8,int(get('NBRLANES') or 2)))
                    offsets=(*struct.unpack_from('<%di'%parts,shape,44),count)
                    for i,j in zip(offsets,offsets[1:]):
                        if j-i<2: continue
                        xyz=shape[44+4*parts+16*i:44+4*parts+16*j]
                        a=key(*struct.unpack_from('<dd',xyz))
                        b=key(*struct.unpack_from('<dd',xyz,len(xyz)-16))
                        if a==b: continue
                        scale=math.cos((y+Y)*math.pi/360)
                        length=sum(math.hypot((u-v)*scale,m-north) for (u,m),(v,north) in
                                   zip(struct.iter_unpack('<dd',xyz),struct.iter_unpack('<dd',memoryview(xyz)[16:])))
                        out.write(HEADER.pack(*a,*b,flags,level+8*direction+32*bool(preferred),lanes,roadnum,
                                              exitno,round(length*111194927),len(xyz)))
                        out.write(xyz)
    tmp.replace(dest)
    return dest

Edge = collections.namedtuple('Edge','a b cost flags lanes number exitno data province')
class Network:
    def __init__(self):
        self.adj=collections.defaultdict(list)
        self.edges=[None]
        self.primary=set()

    def load(self, path):
        with path.open('rb') as f:
            while raw:=f.read(HEADER.size):
                x,y,X,Y,flags,code,lanes,num,label,length,size=HEADER.unpack(raw)
                data=f.read(size)
                if len(data)!=size: raise ValueError('Incomplete cache '+str(path))
                a,b=(x,y),(X,Y)
                if not length: continue
                preferred=code&32
                level=code&7
                factor=1 if preferred else (1.23,1.38,1.85,1.7,2.5,3)[level]
                if flags&FERRY: factor=4
                cost=length*.001*factor + (1600 if flags&FERRY else 0)
                i=len(self.edges)
                self.edges.append(Edge(a,b,cost,flags,lanes,num,label.rstrip(b'\0'),data,path.stem))
                if preferred and not flags&(FERRY|RAMP): self.primary.update((a,b))
                if (code>>3)&3!=2: self.adj[a].append((b,i))
                if (code>>3)&3!=1: self.adj[b].append((a,-i))

    def path(self):
        # Routing constraints are destinations, not vertices of the road.
        # Leave each interchange on the connected carriageway of least cost.
        start=key(-66.382,50.219)
        dest=min((v for e in self.edges[1:] if e.flags&FERRY and e.number==1 for v in (e.a,e.b)),key=lambda v:metres(v,key(-123.27,49.376)))
        a=min(self.primary,key=lambda p:(metres(p,start),p))
        route=[]
        for lon,lat,radius in [(-73.60,45.54,14000),(-75.7,45.42,14000),(-84.32,46.52,16000),
                               (-89.25,48.41,22000),(-97.14,49.89,30000),(-114.07,51.05,25000),
                               (-121.32,50.81,11000),(dest[0]/UNIT,dest[1]/UNIT,1)]:
            goal=key(lon,lat)
            previous={}
            costs={a:0.}
            queue=[(0.,a)]
            while queue:
                cost,u=heapq.heappop(queue)
                if cost!=costs[u]: continue
                if (u in self.primary or u==dest) and metres(u,goal)<radius: break
                for v,idx in self.adj.get(u,()):
                    alt=cost+self.edges[abs(idx)].cost
                    if alt<costs.get(v,math.inf):
                        previous[v]=(u,idx)
                        costs[v]=alt
                        heapq.heappush(queue,(alt,v))
            else:
                near=min(costs,key=lambda p:metres(p,goal))
                raise ValueError(f'No continuous NRN route to {lon},{lat}. Last reachable: {near}, gap {metres(near,goal):.1f} m')
            part=[]
            b=u
            while u!=a:
                u,idx=previous[u]
                part.append(idx)
            route.extend(reversed(part))
            print('NRN via',b,len(route),flush=True)
            a=b
        return route

    def vertices(self,idx):
        xy=[key(*t) for t in struct.iter_unpack('<dd',self.edges[abs(idx)].data)]
        if idx<0: xy.reverse()
        return xy

    def branches(self,route,anchors):
        # Multi-source walk in both directions from exact NRN junctions.
        # Only ramp geometry is admitted, at most 1 km along the ramp graph.
        used=set(map(abs,route))
        ramps=collections.defaultdict(list)
        for i,e in enumerate(self.edges[1:],1):
            if e.flags&RAMP and i not in used:
                ramps[e.a].append(i)
                ramps[e.b].append(-i)
        q=[(0.,k,p) for p,k in anchors.items() if p in ramps]
        heapq.heapify(q)
        visited=set()
        while q:
            distance,owner,p=heapq.heappop(q)
            if p in visited or distance>=1000: continue
            visited.add(p)
            for i in ramps[p]:
                if abs(i) in used: continue
                used.add(abs(i))
                e=self.edges[abs(i)]
                path=[p]
                d=distance
                for t in self.vertices(i)[1:]:
                    seg=metres(path[-1],t)
                    if seg<.01: continue
                    if d+seg>1000:
                        ratio=(1000-d)/seg
                        if 1000-d>.2: path.append(tuple(round(a+(b-a)*ratio) for a,b in zip(path[-1],t)))
                        d=1000
                        break
                    d+=seg
                    path.append(t)
                if len(path)>1:
                    yield owner,path,e
                    heapq.heappush(q,(d,owner,path[-1]))

    def cook(self,out,folder):
        route=self.path()
        anchors={}
        points=[]
        total=0.
        prev=None
        for i in route:
            edge=self.edges[abs(i)]
            xy=self.vertices(i)
            if prev is not None and xy[0]!=prev: raise ValueError('NRN discontinuity')
            anchors[xy[0]]=len(points)
            for a,b in zip(xy,xy[1:]):
                d=metres(a,b)
                if d<.01: continue
                total+=d
                pieces=math.ceil(d/24)
                for k in range(pieces):
                    points.append((tuple(round(u+(v-u)*k/pieces) for u,v in zip(a,b)),edge))
            prev=xy[-1]
        points.append((prev,edge))
        if len(set(self.edges[abs(i)].province for i in route))!=len(PROVINCES):
            raise ValueError('NRN incomplete itinerary')
        ramps=list(self.branches(route,anchors))
        # Survey both flanks on the normal to the routed centreline.
        # These are heights before grading. Keep them even inside a bore.
        coords=[]
        for i,((x,y),_) in enumerate(points):
            a=points[max(0,i-1)][0]
            b=points[min(len(points)-1,i+1)][0]
            cosine=math.cos(math.radians(y/UNIT))
            east,north=(b[0]-a[0])*cosine,b[1]-a[1]
            scale=32.*UNIT/(111194.927*max(math.hypot(east,north),1.e-8))
            dx,dy=round(-north*scale/cosine),round(east*scale)
            coords.extend(((x,y),(x+dx,y+dy),(x-dx,y-dy)))
        for _,xy,_ in ramps: coords.extend(xy)
        elevations=iter(CanadaElevation.profile(folder/'elevation',coords))
        out.write(struct.pack('<8sII',b'OASNRN06',len(points),len(ramps)))
        for (x,y),e in points:
            out.write(struct.pack('<iiHBBfff',x,y,e.number,e.flags,e.lanes,next(elevations),next(elevations),next(elevations)))
        for owner,xy,e in ramps:
            out.write(struct.pack('<II8s',owner,len(xy),e.exitno))
            for p in xy: out.write(struct.pack('<iif',*p,next(elevations)))
        print(f'NRN Sept-Iles - Horseshoe Bay: {total/1000:.2f} km, {len(route)} edges, {len(points)} vertices, {len(ramps)} ramp segments',flush=True)

def main(folder):
    folder.mkdir(parents=True,exist_ok=True)
    target=folder/'route.nrn'
    version=hashlib.sha256(Path(__file__).read_bytes()+Path(CanadaElevation.__file__).read_bytes()).hexdigest()
    stamp=folder/'route.version'
    if stamp.exists() and target.exists() and stamp.read_text().split()==[version,str(target.stat().st_size)]:
        print('NRN cached:',target)
        return
    with concurrent.futures.ThreadPoolExecutor(3) as pool:
        list(pool.map(lambda p:fetch(folder,p),PROVINCES))
    with concurrent.futures.ProcessPoolExecutor(3) as pool:
        files=list(pool.map(extract,[folder]*len(PROVINCES),PROVINCES))
    net=Network()
    for path in files: net.load(path)
    tmp=target.with_suffix('.tmp')
    with tmp.open('wb') as out: net.cook(out,folder)
    tmp.replace(target)
    stamp.write_text(version+' '+str(target.stat().st_size))

if __name__=='__main__':
    main(Path(sys.argv[1]))
