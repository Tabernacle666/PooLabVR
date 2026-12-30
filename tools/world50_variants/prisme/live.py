"""P4 by degree. Each published generation is immutable and independently readable."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import time
import struct
import zlib
import numpy as np
from scipy.fft import dctn
import world50_spatial as base
from build import cells, catalog, crc_record, slot, sync, ptx, RECORD
import compact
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
    t=dctn(z-means[:,None,None].astype(float),axes=(-2,-1),norm='ortho',workers=-1).reshape(len(z),-1)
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

# The wire IDs 1, 2, 3 were already in use. A partial final degree (2)
# resumes its original exact checkpoints. Never demote an old final tile.
BELL,LINE,ARC,ADJUST=4,5,6,7
STAGES=(WAVE,BELL,LINE,ARC,ADJUST,FINAL)
NAMES=dict(zip(STAGES,('wave','bell','line','arc','adjust','exact')))
RANK=np.array([0,1,5,6,2,3,4,5],dtype='u1')
# One bit per block, at most 16 x 16 native grids per World50 degree.
YIELD=struct.Struct('<HBII d32sI')

class Queue:
    def __init__(self,entries):
        self.keys=np.array([key(h) for _,h in entries],dtype='i4')
        self.level=np.zeros(180*360,'u1')
        self.phi=np.radians(self.keys//360-89.5)
        self.cos=np.cos(self.phi)
        self.lam=np.radians(self.keys%360-179.5)
        self.cost=np.zeros(len(self.level),dtype='i4')
        self.rate=np.zeros(len(self.level))
        self.crc={}
        self.history={}
        for _,h in entries:self.cost[key(h)]=cells(h)

    def next(self,at,exclude=None):
        stage=self.level[self.keys]
        if exclude is not None:stage[self.keys==exclude]=FINAL
        order=RANK[stage]
        least=int(order.min())
        if least==len(STAGES):return None
        if at is None:
            # Whole-world breadth first. Within a pass prefer observed error
            # removed per second. Without evidence keep source ordering.
            i=int(np.where(order==least,self.rate[self.keys],-1.).argmax())
        else:
            lat,lon=at
            p,l=np.radians(at)
            d=np.sin((self.phi-p)/2)**2+np.cos(p)*self.cos*np.sin((self.lam-l)/2)**2
            here=min(179,int(lat+90))*360+int(lon+180)%360
            if least==0:d[stage!=0]=np.inf
            d[self.keys==here]=-1
            d[stage==FINAL]=np.inf
            i=int(d.argmin())
        k=int(self.keys[i])
        # A complete flat preview and a legacy partial full search can
        # both proceed straight to completion.
        skip=stage[i]==WAVE and not self.cost[k]
        return k,FINAL if skip else STAGES[order[i]]

    def rates(self,job):
        file=job/'yield'
        if not file.exists():return
        data=file.read_bytes()
        end=len(data)-len(data)%YIELD.size
        if end<len(data):
            with file.open('r+b') as f:f.truncate(end)
        last={}
        for offset in range(0,end,YIELD.size):
            k,stage,prior,crc,rate,mask,check=YIELD.unpack_from(data,offset)
            if (k not in self.crc or stage not in (BELL,LINE,ARC,ADJUST) or
                zlib.crc32(data[offset:offset+YIELD.size-4])!=check):continue
            if stage==BELL or last.get(k)!=prior:self.history[k]={}
            self.history[k][stage]=int.from_bytes(mask,'little')
            last[k]=crc
            if self.crc[k]==crc and np.isfinite(rate) and rate>=0:self.rate[k]=rate
        for k,crc in last.items():
            if self.crc[k]!=crc:self.history.pop(k,None)

    def record(self,job,k,stage,prior,view,stats):
        rate=0.
        if stats['seconds'] and stats['pixels']:
            rate=(stats['before']-stats['after'])/stats['pixels']/stats['seconds']
        self.rate[k]=rate
        mask=sum(1<<i for i,state in enumerate(view) if state==3)
        self.history.setdefault(k,{})[stage]=mask
        row=YIELD.pack(k,stage,prior,self.crc[k],rate,mask.to_bytes(32,'little'),0)[:-4]
        with (job/'yield').open('ab') as f:f.write(row+struct.pack('<I',zlib.crc32(row)))

def path(job,k,level):
    return job/f'{k}-{level}.p4'

def notices(job,entries):
    log=job/'index'
    log.touch(exist_ok=True)
    data=log.read_bytes()
    end=len(data)-len(data)%NOTICE.size
    if end<len(data):
        with log.open('r+b') as f:f.truncate(end)
    last={}
    for k,level,crc in NOTICE.iter_unpack(data[:end]):
        base.require(k in entries and 0<level<len(RANK),'Index Prisme invalide')
        # A later notice may repair a damaged file. Never promote a stale
        # checkpoint from another source: the header is verified below.
        last[k]=level,crc
    return last

def checked(job,h,level,crc):
    raw=path(job,key(h),level).read_bytes()
    at=base.HEADER.size
    base.require(raw[:at]==base.HEADER.pack(*h) and len(raw)>=at+RECORD.size
                 and zlib.crc32(raw)==crc,f'Prisme : tuile {key(h)} corrompue')
    lat,lon,digest,n,m,check=RECORD.unpack_from(raw,at)
    start=at+RECORD.size
    base.require((lat,lon,digest)==(h[1],h[2],h[8]) and len(raw)==start+n+m and
                 4<=n<=324*cells(h) and m and
                 zlib.crc32(memoryview(raw)[start:],zlib.crc32(raw[at:start-4]))==check,
                 f'Prisme : enregistrement invalide {key(h)}')
    return raw[start:start+n],raw[start+n:],len(raw)

def effort(packed,count):
    # Wave packets always have 80 words except for exactly constant source
    # grids, recognizable from the P4 index without expanding any heights.
    if len(packed)==4:return 0
    if len(packed)==324*count:
        return int(np.count_nonzero(np.frombuffer(packed,'<u4').reshape(count,81)[:,1]!=compact.WORD.unpack(compact.END)[0]))
    base.require(len(packed)>=count*4,'Index P4 incomplet')
    return int(np.count_nonzero(np.frombuffer(packed,'u1',count*4)[3::4]))

def recover(job,entries,queue,progress):
    last=notices(job,entries)
    size=0
    for n,(k,(level,crc)) in enumerate(last.items()):
        progress('RESUME',n,len(last),n,len(last))
        h=entries[k][1]
        try:packed,_,length=checked(job,h,level,crc)
        except (ValueError,FileNotFoundError) as exc:
            print('Prisme : reconstruction ciblée',k,exc,flush=True)
            continue
        size+=length
        queue.level[k]=level
        queue.crc[k]=crc
        if level==FINAL:
            queue.cost[k]=0
            slot(job,h).unlink(missing_ok=True)
        else:
            queue.cost[k]=effort(packed,cells(h))
    queue.rates(job)
    return size

def verify_final(job,entries,progress):
    # Read back the actual published bytes, including inherited degrees,
    # before the launcher is allowed to remove prism.pending.
    last=notices(job,entries)
    total=len(entries)
    size=0
    proof=hashlib.sha256()
    base.require(len(last)==total,'Couverture Prisme incomplète')
    for n,(k,(_,h)) in enumerate(entries.items(),1):
        level,crc=last[k]
        base.require(level==FINAL,f'Affinage manquant pour {k}')
        _,_,length=checked(job,h,level,crc)
        size+=length
        proof.update(NOTICE.pack(k,level,crc))
        progress('CHECK',n,total,n,total,dict(preview=total,final=total,bytes=size))
    base.publish(job/'verified',f'{total} {size} {proof.hexdigest()}\n')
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
    crc=zlib.crc32(raw)
    with (job/'index').open('ab') as f:
        f.write(NOTICE.pack(k,level,crc))
        sync(f)
    delta=len(raw)
    if level==FINAL:slot(job,h).unlink(missing_ok=True)
    for previous in (*STAGES,NEAR):
        if previous in (level,FINAL):continue
        if level not in (NEAR,FINAL) and RANK[previous]>=RANK[level]:continue
        old=path(job,k,previous)
        try:
            length=old.stat().st_size
            old.unlink()
            delta-=length
        except OSError:pass # May still be mapped in a running game.
    return delta,crc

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

def write_cell(f,i,packet):
    base.require(len(packet)==324,'Bloc Prisme incomplet')
    body=struct.pack('<H',i)+packet
    f.write(body+struct.pack('<I',zlib.crc32(body)))

def fill_tail(job,h,keys,at):
    # A borrowed lane is persisted under the NEXT degree's source header
    # and original packet coordinate. Never replace any partial checkpoint.
    out=slot(job,h)
    if out.exists():return (),None
    order=nearest(h,at) if at else range(len(keys))
    ids=[i for i in order if len(keys[i])!=324]
    def save(packets):
        with out.open('xb') as f:
            f.write(base.HEADER.pack(*h))
            for i,packet in zip(ids,packets):write_cell(f,i,packet)
            sync(f)
    return (keys[i] for i in ids),save

def refine(job,h,keys,target,encoder,report,intermediate,borrow=None,incumbent=None,view=None):
    count=len(keys)
    stamp=base.HEADER.pack(*h)
    checkpoint=slot(job,h)
    packets=[None]*count
    # Persist coordinates as well as packets. The player can change the
    # processing order at every resume without permuting the P4 output.
    with checkpoint.open('r+b' if checkpoint.exists() else 'w+b') as f:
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
            if view is not None:view[i]=1
            done+=1
        f.truncate()
        order=nearest(h,target) if target else range(count)
        pending=[i for i in order if packets[i] is None]
        published=False
        def tick():
            nonlocal published
            f.flush() # commit the previous batch to the OS before a pause
            if view is not None:
                for i in pending[done-(count-len(pending)):][:encoder.running]:view[i]=2
            report(done)
            # Publish the first finished CUDA batch around the selected
            # location, while the other packets still display their waves.
            if not published and intermediate and done and done<count and encoder.checked:
                sync(f)
                preview=incumbent
                mixed=b''.join(v or preview[324*i:324*(i+1)] for i,v in enumerate(packets))
                intermediate(mixed)
                published=True
        # Reuse identical int16 grids even across interrupted/reordered batches.
        known={keys[i]:v for i,v in enumerate(packets) if v is not None and len(keys[i])!=324}
        batch=encoder.prepared([known.get(keys[i],keys[i]) for i in pending],tick,borrow)
        for i,packet in zip(pending,batch,strict=True):
            write_cell(f,i,packet)
            packets[i]=packet
            if view is not None:view[i]=1
            done+=1
        sync(f)
    return b''.join(packets)

def extent(h,i):
    y,x=divmod(i,(h[3]+143)//144)
    return min(144,h[3]-144*x),min(144,h[4]-144*y)

def revisit(device,history,ids,grids,dims,prior,packets,metrics):
    # One bit per native block, per family. Only wake a previously defeated
    # family after a later pass actually changed that block's residual.
    changed=sum(1<<i for j,i in enumerate(ids) if packets[j]!=prior[j*324:j*324+324])
    for level in (BELL,LINE,ARC):
        if level not in history:continue
        later=changed
        for stage in (LINE,ARC):
            if stage>level:later|=history.get(stage,0)
        eligible=later & ~history[level]
        subset=[j for j,i in enumerate(ids) if eligible&(1<<i)]
        if not subset:continue
        out,scores=device.challenge(NAMES[level],grids[subset],b''.join(packets[j] for j in subset),
                                    [dims[j] for j in subset])
        for j,packet,values in zip(subset,out,scores,strict=True):
            if packet!=packets[j]:
                packets[j]=packet
                changed|=1<<ids[j]
                metrics[j,2:]=values[2:]

def advance(job,h,level,crc,keys,prior,target,encoder,report,stats,reference=None,partial=False,view=None,history=None):
    """Choose separately at every native block. The final lab packet remains
    reproducible in the old slot until its comparison is safely published."""
    exact=level==FINAL
    label=NAMES[level]
    count=len(keys)
    active=[i for i in (nearest(h,target) if target else range(count)) if len(keys[i])!=324]
    winner=[prior[i*324:i*324+324] for i in range(count)]
    if exact and partial:
        active=[i for i in active if reference[i*324:i*324+324]!=winner[i]]
    if not active:return prior
    if view is not None:
        for i,g in enumerate(keys):
            if len(g)==324:view[i]=1
    # Partial comparisons are cheap. For independent passes, store the winning
    # bytes (including losers which retained the previous bytes), keyed to
    # the exact incumbent CRC, so a restart won't re-run rejected proposals.
    tmp=slot(job,h).with_suffix('.'+label+'.part')
    f=None
    restored=set()
    try:
        if not exact:
            stamp=base.HEADER.pack(*h)+struct.pack('<I',crc)
            f=tmp.open('r+b' if tmp.exists() else 'w+b')
            if f.read(len(stamp))!=stamp:
                f.seek(0);f.truncate();f.write(stamp)
            valid=set(active)
            while True:
                pos=f.tell()
                data=f.read(CELL.size)
                if len(data)!=CELL.size:break
                i,b,check=CELL.unpack(data)
                if i not in valid or zlib.crc32(data[:-4])!=check:break
                valid.remove(i)
                restored.add(i)
                if view is not None:view[i]=3 if b!=winner[i] else 1
                winner[i]=b
            f.seek(pos);f.truncate()
        pending=[i for i in active if i not in restored]
        if pending and not encoder.checked:
            encoder.open(lambda:report(count-len(pending)))
        while pending:
            ids=pending[:encoder.device.capacity]
            encoder.running=len(ids)
            try:
                if not exact:
                    if view is not None:
                        for i in ids:view[i]=2
                    report(count-len(pending))
                grids=np.frombuffer(b''.join(keys[i] for i in ids),'<i2').reshape(-1,144,144)
                before=b''.join(winner[i] for i in ids)
                dims=[extent(h,i) for i in ids]
                ref=b''.join(reference[324*i:324*i+324] for i in ids) if exact else None
                start=time.perf_counter()
                packets,metrics=encoder.device.challenge(label,grids,before,dims,ref)
                if level==ADJUST and history:
                    revisit(encoder.device,history,ids,grids,dims,before,packets,metrics)
                stats['seconds']+=time.perf_counter()-start
            finally:encoder.running=0
            for i,packet,errors,(w,r) in zip(ids,packets,metrics,dims,strict=True):
                base.require(len(packet)==324 and errors[2]<=errors[0] and
                             (exact or errors[3]<=errors[1]),'Régression Prisme')
                stats['before']+=float(errors[0])
                stats['after']+=float(errors[2])
                stats['pixels']+=w*r
                stats['tested']+=1
                stats['won']+=int(packet!=winner[i])
                if view is not None:view[i]=3 if packet!=winner[i] else 1
                winner[i]=packet
                if f:write_cell(f,i,packet)
            if f:f.flush()
            del pending[:len(ids)]
        if f:sync(f)
    finally:
        if f:f.close()
    return b''.join(winner)

def work(reader,job,progress,encoder,restore,storage):
    ordered,end=catalog(reader,progress)
    entries={key(h):(pos,h) for pos,h in ordered}
    queue=Queue(ordered)
    token=job/'source.sha256'
    signature=hashlib.sha256(b''.join(base.HEADER.pack(*h) for _,h in ordered)).hexdigest()
    if token.exists():base.require(token.read_text('ascii')==signature,'Source World50 différente')
    else:base.publish(token,signature)
    mask=bytearray(180*360)
    for k in entries:mask[k]=1
    coverage=job/'coverage'
    if not coverage.exists() or coverage.read_bytes()!=mask:
        tmp=job/'coverage.new'
        tmp.write_bytes(mask)
        tmp.replace(coverage)
    size=recover(job,entries,queue,progress)
    count=len(entries)
    ranks=RANK[queue.level[queue.keys]]
    counts=[int((ranks>i).sum()) for i in range(len(STAGES))]
    left=[int(queue.cost[queue.keys[ranks<=i]].sum()) for i in range(len(STAGES))]
    initial=(bytes(mask),queue.level.tobytes())
    class Redirect(Exception):pass
    def prepare(item):
        k,level=item
        pos,h=entries[k]
        prior=None
        if level!=WAVE:
            packed,labels,_=checked(job,h,queue.level[k],queue.crc[k])
            if level==FINAL and queue.level[k]==WAVE and not queue.cost[k]:
                return None,labels,packed
            prior=getattr(restore,'expand',compact.expand)(packed,cells(h))
        reader.seek(pos)
        header,data=base.read_tile(reader,base.Z3,end)
        base.require(header==h,'Source World50 modifiée')
        z,labels=restore(h,data)
        keys=encoder.prepare(z)
        return keys,labels,waves(keys) if level==WAVE else prior

    with ThreadPoolExecutor(max_workers=1,thread_name_prefix='Prisme-Z3') as pool:
        ahead=future=None
        while counts[-1]<count:
            target=focus(job)
            item=queue.next(target)
            k,level=item
            h=entries[k][1]
            original=queue.level[k]
            index=int(RANK[level])-1
            if item!=ahead:
                if future is not None:future.cancel()
                future=pool.submit(prepare,item)
            keys,labels,prepared=future.result()
            ahead=queue.next(target,exclude=k)
            future=pool.submit(prepare,ahead) if ahead else None
            stats=dict(before=0.,after=0.,tested=0,won=0,pixels=0,seconds=0.)
            def borrow():
                if (not ahead or ahead[1]!=FINAL or not future.done() or future.exception() is not None
                        or focus(job)!=target):return (),None
                more=future.result()[0]
                return fill_tail(job,entries[ahead[0]][1],more,target) if more else ((),None)
            view=bytearray(cells(h))
            def report(j,committed=False):
                nonlocal initial
                done=counts[index]
                details=dict(pass_id=NAMES[level],gpu=storage.name,block=j,blocks=cells(h),
                             bytes=size,location=f'{h[1]}°, {h[2]}°',preview=counts[0],final=counts[-1],
                             batch=encoder.running,validating=level!=WAVE and not encoder.checked and bool(queue.cost[k]),
                             boundary=committed and done==count,remaining=left[index],at=k,
                             counts=tuple(counts),view=bytes(view),cols=(h[3]+143)//144,near=target is not None,
                             preview_left=left[0],searched=getattr(encoder,'processed',0),
                             gpu_time=getattr(encoder,'batch_time',0.))
                if initial:
                    details['initial']=initial
                    initial=None
                if committed:
                    details['change']=(k,index+1)
                    if stats['pixels']:details['result']=dict(stats,location=details['location'],view=bytes(view),cols=details['cols'])
                progress('PACK',done,count,done,count,details)
                if level!=WAVE and not committed:
                    now=focus(job)
                    if now and now!=target:
                        a,b=now
                        here=min(179,int(a+90))*360+int(b+180)%360
                        if here!=k and here in entries and queue.level[here]!=FINAL:raise Redirect
            def send(raw,stage):
                nonlocal size
                if keys is None:packed=prepared
                else:
                    packed=storage.pack(raw)
                    base.require(restore.verify(packed,len(packed),raw,cells(h)),'Prisme : contrôle P4 invalide')
                delta,crc=publish(job,h,stage,packed,labels)
                size+=delta
                queue.crc[k]=crc
                queue.level[k]=stage
            def first_batch(mixed):
                provisional=advance(job,h,FINAL,0,keys,prepared,target,encoder,report,
                                    stats.copy(),mixed,partial=True)
                if provisional!=prepared:send(provisional,NEAR)
            local=target and h[1]<=target[0]<h[1]+1 and h[2]<=target[1]<h[2]+1
            interim=first_batch if local and original!=NEAR else None
            try:
                report(0)
                if level==WAVE or keys is None:raw=prepared
                elif level==FINAL:
                    ref=refine(job,h,keys,target,encoder,report,interim,borrow,prepared,view)
                    raw=advance(job,h,level,0,keys,prepared,target,encoder,report,stats,ref,view=view)
                else:
                    previous_crc=queue.crc[k]
                    raw=advance(job,h,level,previous_crc,keys,prepared,target,encoder,report,stats,
                                view=view,history=queue.history.get(k))
            except Redirect:continue
            send(raw,level)
            if level not in (WAVE,FINAL):
                slot(job,h).with_suffix('.'+NAMES[level]+'.part').unlink(missing_ok=True)
                queue.record(job,k,level,previous_crc,view,stats)
            old=int(queue.cost[k])
            if level==WAVE:queue.cost[k]=sum(len(grid)!=324 for grid in keys)
            elif level==FINAL:queue.cost[k]=0
            for i in range(int(RANK[original]),len(STAGES)):
                if i<=index:
                    counts[i]+=1
                    left[i]-=old
                else:left[i]+=int(queue.cost[k])-old
            report(cells(h),committed=True)
    return verify_final(job,entries,progress)

def run(reader,job,progress):
    image=ptx(job.parents[2])
    storage=GPU(image,storage=True)
    encoder=Encoder(image)
    try:return work(reader,job,progress,encoder,Source(job),storage)
    finally:
        try:encoder.close()
        finally:storage.close()
