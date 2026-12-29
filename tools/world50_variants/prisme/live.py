"""P4 by degree. Each published generation is immutable and independently readable."""
import hashlib
import os
import struct
import zlib
import numpy as np
from scipy.fft import dctn
import world50_spatial as base
from build import cells, catalog, crc_record, slot, sync, ptx
from search324 import Encoder
from cuda324 import GPU
from z3 import Source

# uint16 worldwide degree id, generation, CRC over the source header and P4 record.
NOTICE=struct.Struct('<HHI')
WAVE,NEAR,FINAL=1,2,3
CELL=struct.Struct("<H324sI")

def key(h):
    return (h[1]+90)*360+h[2]+180

def waves(keys):
    # One orthogonal transform per nonconstant grid. Keep stable ties, including
    # at the cut, and use exactly the R4 encoding of a cosine coefficient.
    nonflat=[x for x in keys if len(x)!=324]
    if not nonflat:return b''.join(keys)
    z=np.frombuffer(b''.join(nonflat),'<i2').reshape(-1,144,144)
    means=z.mean((1,2)).astype('<f4')
    t=dctn(z-means[:,None,None].astype(float),axes=(-2,-1),norm='ortho').reshape(len(z),-1)
    out=np.empty((len(z),81),'<u4')
    out[:,0]=means.view('<u4')
    for i,row in enumerate(abs(t)):
        cutoff=np.partition(row,-80)[-80]
        above=np.flatnonzero(row>cutoff)
        keep=np.concatenate((above,np.flatnonzero(row==cutoff)[:80-len(above)]))
        keep=keep[np.argsort(-row[keep],kind='stable')]
        out[i,1:]=(keep.astype('<u4')<<16)|(t[i,keep]/144).astype('<f2').view('<u2')
    packets=iter(out)
    return b''.join(x if len(x)==324 else next(packets).tobytes() for x in keys)

def focus(job):
    try:
        with base.shared(job/'focus') as f:lat,lon=map(float,f.read().split())
        if -90<=lat<=90 and -180<=lon<=180:return lat,lon
    except (OSError,ValueError):pass
    return None

class Queue:
    def __init__(self,entries):
        self.keys=np.array([key(h) for _,h in entries],dtype='i4')
        self.level=np.zeros(180*360,'u1')
        self.phi=np.radians(self.keys//360-89.5)
        self.cos=np.cos(self.phi)
        self.lam=np.radians(self.keys%360-179.5)
        self.preview=True

    def next(self,at):
        stage=self.level[self.keys]
        if at is None:
            # When nobody is playing finish the fast global sweep first.
            i=int(stage.argmin())
        else:
            lat,lon=at
            p,l=np.radians(at)
            d=np.sin((self.phi-p)/2)**2+np.cos(p)*self.cos*np.sin((self.lam-l)/2)**2
            # Always include the degree containing the player, even at a corner.
            here=(min(179,int(lat+90))*360+int(lon+180)%360)
            d[self.keys==here]=-1
            d[stage==FINAL]=np.inf
            i=int(d.argmin())
            # Interleave outward coverage and exact search. A new arrival
            # preempts either stream at a checkpoint.
            if d[i]>=0 and self.preview and np.any(stage==0):
                d[stage!=0]=np.inf
                i=int(d.argmin())
            self.preview=not self.preview
        return int(self.keys[i]),FINAL if stage[i] else WAVE

def path(job,k,level):
    return job/f'{k}-{level}.p4'

def recover(job,entries,queue,progress):
    log=job/'index'
    log.touch(exist_ok=True)
    data=log.read_bytes()
    end=len(data)-len(data)%NOTICE.size
    if end<len(data):
        with log.open('r+b') as f:f.truncate(end)
    last={}
    for k,level,crc in NOTICE.iter_unpack(data[:end]):
        base.require(k in entries and level in (WAVE,NEAR,FINAL),'Index Prisme invalide')
        if level>=last.get(k,(0,))[0]:last[k]=(level,crc)
    size=0
    for n,(k,(level,crc)) in enumerate(last.items()):
        progress('RESUME',n,len(last),n,len(last))
        file=path(job,k,level)
        if not file.exists():continue
        raw=file.read_bytes()
        if raw[:base.HEADER.size]!=base.HEADER.pack(*entries[k][1]) or zlib.crc32(raw)!=crc:
            raise ValueError(f'Prisme : tuile {k} corrompue')
        size+=len(raw)
        queue.level[k]=level
        if level==FINAL:slot(job,entries[k][1]).unlink(missing_ok=True)
    return size

def publish(job,h,level,packed,labels):
    k=key(h)
    raw=base.HEADER.pack(*h)+crc_record(h,packed,labels)+packed+labels
    dest=path(job,k,level)
    tmp=dest.with_suffix('.part')
    with tmp.open('wb') as f:
        f.write(raw)
        sync(f)
    tmp.replace(dest)
    with (job/'index').open('ab') as f:
        f.write(NOTICE.pack(k,level,zlib.crc32(raw)))
        sync(f)
    delta=len(raw)
    if level==FINAL:slot(job,h).unlink(missing_ok=True)
    for previous in range(WAVE,level):
        old=path(job,k,previous)
        try:
            length=old.stat().st_size
            old.unlink()
            delta-=length
        except OSError:pass # May still be mapped in a running game.
    return delta

def nearest(h,target):
    # Order by distance to the centre of each actual footprint. At the edge
    # of the degree a packet can be narrower than the padded CUDA grid.
    w,rows=h[3:5]
    x=np.arange(0,w,144)
    y=np.arange(0,rows,144)
    north=np.radians(h[1]+1-(y+np.minimum(y+144,rows))/(2*rows))
    east=np.radians(h[2]+(x+np.minimum(x+144,w))/(2*w))
    p,l=np.radians(target)
    distance=np.sin((north[:,None]-p)/2)**2+np.cos(north[:,None])*np.cos(p)*np.sin((east-l)/2)**2
    return np.argsort(distance.ravel(),kind='stable').tolist()

def refine(job,h,keys,target,encoder,report,intermediate):
    count=len(keys)
    stamp=base.HEADER.pack(*h)
    path=slot(job,h)
    packets=[None]*count
    # Persist coordinates as well as packets. The player can change the
    # processing order at every resume without permuting the P4 output.
    with path.open('r+b' if path.exists() else 'w+b') as f:
        if f.read(len(stamp))!=stamp:
            f.seek(0);f.truncate();f.write(stamp)
        done=0
        while done<count:
            pos=f.tell()
            raw=f.read(CELL.size)
            if len(raw)!=CELL.size:
                f.seek(pos);break
            i,packet,crc=CELL.unpack(raw)
            if i>=count or packets[i] is not None or zlib.crc32(raw[:-4])!=crc:
                f.seek(pos);break
            packets[i]=packet
            done+=1
        f.truncate()
        order=nearest(h,target) if target else range(count)
        pending=[i for i in order if packets[i] is None]
        published=False
        def tick():
            nonlocal published
            report(done)
            # Publish the first finished CUDA batch around the selected
            # location, while the other packets still display their waves.
            if not published and intermediate and done and done<count and encoder.checked:
                sync(f)
                preview=waves(keys)
                mixed=b''.join(v or preview[324*i:324*(i+1)] for i,v in enumerate(packets))
                intermediate(mixed)
                published=True
        batch=encoder.prepared([keys[i] for i in pending],tick,None)
        for i,packet in zip(pending,batch,strict=True):
            base.require(len(packet)==324,'Bloc Prisme incomplet')
            body=struct.pack('<H',i)+packet
            f.write(body+struct.pack('<I',zlib.crc32(body)))
            f.flush()
            packets[i]=packet
            done+=1
        sync(f)
    return b''.join(packets)

def work(reader,job,progress,encoder,restore,storage):
    ordered,end=catalog(reader,progress)
    entries={key(h):(pos,h) for pos,h in ordered}
    queue=Queue(ordered)
    token=job/'source.sha256'
    signature=hashlib.sha256(b''.join(base.HEADER.pack(*h) for _,h in ordered)).hexdigest()
    if token.exists():
        base.require(token.read_text('ascii')==signature,'Source World50 différente')
    else:base.publish(token,signature)
    # A missing tile in the coverage mask is ocean or outside the DEM.
    # A covered destination is allowed to descend as soon as its preview lands.
    mask=bytearray(180*360)
    for k in entries:mask[k]=1
    tmp=job/'coverage.new'
    tmp.write_bytes(mask)
    tmp.replace(job/'coverage')
    size=recover(job,entries,queue,progress)
    count=len(entries)
    preview=int(np.count_nonzero(queue.level))
    final=int(np.count_nonzero(queue.level==FINAL))
    class Redirect(Exception):pass
    while final<count:
        target=focus(job)
        k,level=queue.next(target)
        pos,h=entries[k]
        reader.seek(pos)
        header,data=base.read_tile(reader,base.Z3,end)
        base.require(header==h,'Source World50 modifiée')
        z,labels=restore(h,data)
        keys=encoder.prepare(z)
        def report(j):
            name='Ondes' if level==WAVE else 'Affinage CUDA'
            progress('PACK',final,count,preview+final,2*count,
                     dict(gpu=f'{storage.name} · {name}',block=j,blocks=cells(h),bytes=size,
                          location=f'{h[1]}°, {h[2]}°',preview=preview,final=final,
                          batch=encoder.running,validating=level==FINAL and not encoder.checked))
            if level==FINAL:
                now=focus(job)
                if now and now!=target:
                    a,b=now
                    here=min(179,int(a+90))*360+int(b+180)%360
                    if here!=k and here in entries and queue.level[here]!=FINAL:raise Redirect
        def send(raw,stage):
            nonlocal size
            packed=storage.pack(raw)
            base.require(restore.verify(packed,len(packed),raw,cells(h)),'Prisme : contrôle P4 invalide')
            size+=publish(job,h,stage,packed,labels)
            queue.level[k]=stage
        local=target and h[1]<=target[0]<h[1]+1 and h[2]<=target[1]<h[2]+1
        interim=(lambda mixed:send(mixed,NEAR)) if local and queue.level[k]==WAVE else None
        try:
            report(0)
            raw=waves(keys) if level==WAVE else refine(job,h,keys,target,encoder,report,interim)
        except Redirect:continue
        send(raw,level)
        if level==WAVE:preview+=1
        else:final+=1
    progress('CHECK',count,count,count,count,dict(bytes=size,preview=count,final=count))
    return size

def run(reader,job,progress):
    image=ptx(job.parents[2])
    storage=GPU(image,storage=True)
    encoder=Encoder(image)
    try:return work(reader,job,progress,encoder,Source(job),storage)
    finally:
        try:encoder.close()
        finally:storage.close()
