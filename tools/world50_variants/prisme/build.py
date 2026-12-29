"""Prisme recipe. W50DICT1 is a mapped address space, no shared shapes."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import time
import zlib

import world50_dictionary as wd
import world50_spatial as base

MAGIC=b'OASW50P4'
# Exact Courbes324 Git recipe cloned for this encoder. Other versions may
# make different decisions, even if their output format is also R4.
REFERENCE='d84c012519c44635ed4bfa9e04a128ce2fe1746d'
RECORD=struct.Struct('<hhQIII')  # south, west, Z3 digest, relief bytes, cover bytes, CRC
ADDRESS=struct.Struct('<Q')
TABLE=180*360*ADDRESS.size
FIRST=wd.PREFIX.size+TABLE
PACKET=struct.Struct('<324sI')
SIDE=144

def libraries(job):
    # The recipe runs in its own interpreter, never install into the launcher's Python.
    os.environ['OPENBLAS_NUM_THREADS']='1'
    os.environ['MKL_NUM_THREADS']='1'
    from importlib.metadata import version, PackageNotFoundError
    try:
        if version('numpy')=='2.3.5' and version('scipy')=='1.17.0':return
    except PackageNotFoundError:pass
    folder=job.parents[3]/'prisme-tools'
    folder.mkdir(exist_ok=True,parents=True)
    dst=folder/('numpy2.3.5-scipy1.17.0-'+sys.implementation.cache_tag)
    if not dst.exists():
        with tempfile.TemporaryDirectory(dir=folder) as tmp:
            packages=Path(tmp)/'packages'
            subprocess.run([sys.executable,'-m','pip','install','--disable-pip-version',
                            '--only-binary=:all:','--target',str(packages),
                            'numpy==2.3.5','scipy==1.17.0'],check=True,
                           creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0))
            try:packages.rename(dst)
            except FileExistsError:
                if not dst.is_dir():raise
    sys.path.insert(0,str(dst))

def ptx(cache):
    src=Path(__file__).with_name('correlation.cu')
    key=hashlib.sha256(src.read_bytes().replace(b'\r\n',b'\n')).hexdigest()
    image=(cache.parent/'prisme-tools'/(key+'.ptx')).read_bytes()
    base.require(len(image)>32 and hashlib.sha256(image[32:]).digest()==image[:32],
                 'Module Prisme CUDA invalide')
    return image[32:]

def cells(h):
    return ((h[3]+SIDE-1)//SIDE)*((h[4]+SIDE-1)//SIDE)

def catalog(reader,progress,sizes=None):
    count,end=base.footer(reader)
    entries=[]
    seen=set()
    for i in range(count):
        at=reader.tell()
        h=base.HEADER.unpack(reader.read(base.HEADER.size))
        base.require(h[0]==base.Z3 and -90<=h[1]<90 and -180<=h[2]<180 and
                     h[1:3] not in seen and 0<h[3]<=base.ROWS and h[4]==base.ROWS and
                     h[6]==128 and reader.tell()+h[7]<=end,'Catalogue Z3 incompatible')
        seen.add(h[1:3])
        entries.append((at,h))
        if sizes is not None:
            # Exact offset in the reference R4 file. Labels are unchanged.
            pages=((h[3]+127)//128)*((h[4]+127)//128)
            index=pages*base.ENTRY.size
            base.require(index<=h[7],'Index Z3 incomplet')
            labels=sum(e[2] for e in base.ENTRY.iter_unpack(reader.read(index)))
            sizes.append(RECORD.size+324*cells(h)+index+pages+labels+base.HEADER.size)
        reader.seek(at+base.HEADER.size+h[7])
        if i%360==0:progress('RESUME',i,count,reader.tell(),end)
    base.require(reader.tell()==end,'Fin du catalogue Z3 invalide')
    return entries,end

def crc_record(h,heights,cover):
    raw=RECORD.pack(*h[1:3],h[8],len(heights),len(cover),0)[:-4]
    crc=zlib.crc32(cover,zlib.crc32(heights,zlib.crc32(raw)))
    return raw+struct.pack('<I',crc)

def resume(out,entries,offsets,progress):
    length=out.seek(0,2)
    if length<FIRST:
        out.seek(0)
        out.write(bytes(FIRST))
        return 0
    out.seek(FIRST)
    for i,(_,h) in enumerate(entries):
        at=out.tell()
        raw=out.read(RECORD.size)
        if len(raw)<RECORD.size:
            out.seek(at);break
        lat,lon,sig,n,m,crc=RECORD.unpack(raw)
        base.require((lat,lon)==h[1:3] and sig==h[8],'Prisme : autre source à la reprise')
        if not 4<=n<=324*cells(h) or m>h[7] or n+m>length-out.tell():
            out.seek(at);break
        payload=out.read(n+m)
        if zlib.crc32(payload,zlib.crc32(raw[:-4]))!=crc:
            # Only the interrupted final degree can be regenerated in place.
            base.require(out.tell()==length,'Prisme : archive partielle corrompue')
            out.seek(at);break
        offsets.append(at-wd.PREFIX.size)
        progress('RESUME',i+1,len(entries),out.tell(),length)
    out.truncate()
    return len(offsets)

def sync(f):
    f.flush()
    os.fsync(f.fileno())

def slot(job,h):
    return job/f'degree-{h[1]}-{h[2]}.part'

def write_packets(f,packets):
    for packet in packets:
        base.require(len(packet)==324,'Prisme : bloc incomplet')
        f.write(PACKET.pack(packet,zlib.crc32(packet)))

def prepare(reader,end,entry,cache,signature,at,size,restore,encoder):
    # One reader, one nvCOMP stream, at most one tile ahead. No access to
    # the writer, Python CUDA search context or Tk progress from this thread.
    import z3
    pos,h=entry
    reader.seek(pos)
    header,data=base.read_tile(reader,base.Z3,end)
    base.require(h==header,'Source Z3 modifiée')
    raw,labels=prior(cache,signature,h,at,size)
    if labels is not None:
        if labels==z3.labels_of(h,data):return raw,labels,None
        raw=b''
    z,cover=restore(h,data)
    return raw,cover,encoder.prepare(z)

def degree(job,h,encoder,report,seed,keys,borrow):
    count=cells(h)
    stamp=base.HEADER.pack(*h)
    path=slot(job,h)
    output=bytearray()
    with path.open('r+b' if path.exists() else 'w+b') as f:
        if f.read(len(stamp))!=stamp:
            f.seek(0);f.truncate();f.write(stamp)
        while len(output)<count*324:
            pos=f.tell()
            data=f.read(PACKET.size)
            if len(data)!=PACKET.size or zlib.crc32(data[:324])!=int.from_bytes(data[324:],'little'):
                f.seek(pos);break
            output.extend(data[:324])
        f.truncate()
        if len(seed)>len(output) and seed.startswith(output):
            write_packets(f,(seed[k:k+324] for k in range(len(output),len(seed),324)))
            output.extend(seed[len(output):])
            sync(f)
        first=len(output)//324
        # Reuse matching grids even when a tile was split over two launches
        # by a restart or a prefetched batch. Keys are complete int16 bytes.
        known={key:bytes(output[i*324:(i+1)*324]) for i,key in enumerate(keys[:first])
               if isinstance(key,bytes) and len(key)>324}
        remaining=[known.get(key,key) for key in keys[first:]] if known else keys[first:]
        def tick():report(len(output)//324)
        for packet in encoder.prepared(remaining,tick,borrow):
            base.require(len(packet)==324,'Prisme : bloc incomplet')
            f.write(PACKET.pack(packet,zlib.crc32(packet)))
            f.flush()
            output.extend(packet)
        sync(f)
    base.require(len(output)==324*count,'Grille de relief incomplète')
    return bytes(output)

def spare(job,h,future):
    if not future or not future.done() or future.exception() is not None:
        return (),None
    seed,_,keys=future.result()
    if keys is None or seed or slot(job,h).exists():return (),None
    def save(packets):
        # A torn write is recovered by the same prefix CRC scan as a
        # regular batch. The next degree never overwrites the current one.
        with slot(job,h).open('xb') as f:
            f.write(base.HEADER.pack(*h))
            write_packets(f,packets)
            sync(f)
    return keys,save

def finish(out,entries,offsets,progress):
    end=out.tell()
    table=bytearray(TABLE)
    for (_,h),pos in zip(entries,offsets,strict=True):
        ADDRESS.pack_into(table,((h[1]+90)*360+h[2]+180)*8,pos)
    out.seek(wd.PREFIX.size);out.write(table)
    out.seek(wd.PREFIX.size)
    crc=0
    while out.tell()<end:
        chunk=out.read(min(wd.CHUNK,end-out.tell()))
        base.require(chunk,'Données de relief tronquées')
        crc=zlib.crc32(chunk,crc)
        progress('CHECK',0,len(entries),out.tell(),end)
    raw=wd.PREFIX.pack(wd.MAGIC,MAGIC,end-wd.PREFIX.size,1,0)[:-4]
    out.seek(0);out.write(raw+wd.DIRECTORY.pack(zlib.crc32(raw,crc)))
    out.seek(end)
    crc=0
    for _,h in entries:
        row=base.HEADER.pack(MAGIC,*h[1:7],0,base.digest(b''))
        out.write(row);crc=zlib.crc32(row,crc)
    out.write(wd.DIRECTORY.pack(crc))
    out.write(base.END.pack(b'W50READY',len(entries),out.tell()))
    sync(out)

def prior(cache,signature,h,at,size):
    # Snapshot only flushed, verified records. Never lock or wait for the
    # other worker. Sharing violations, different inputs and torn records
    # all fall through to our own GPU search.
    job=cache/'jobs/courbes324'/REFERENCE
    published=cache/'variants/courbes324'/REFERENCE/'Courbes324.gpu'
    try:
        if (job/'courbes.source').read_text('ascii')!=signature:return b'',None
        path=published if published.is_file() else job/'output.part'
        if path.is_file():
            with base.shared(path) as f:
                f.seek(at)
                block=f.read(size)
            if len(block)==size:
                n=324*cells(h)
                heights=block[RECORD.size:RECORD.size+n]
                cover=block[RECORD.size+n:]
                if block[:RECORD.size]==crc_record(h,heights,cover):return heights,cover
        with base.shared(job/'degree.part') as f:
            if f.read(base.HEADER.size)!=base.HEADER.pack(*h):return b'',None
            seed=bytearray()
            for _ in range(cells(h)):
                record=f.read(PACKET.size)
                if len(record)!=PACKET.size:break
                packet,crc=PACKET.unpack(record)
                if zlib.crc32(packet)!=crc:break
                seed.extend(packet)
            return bytes(seed),None
    except (OSError,UnicodeError):
        return b'',None

def bake(reader,partial,progress,encoder,restore,pack):
    sizes=[]
    entries,end=catalog(reader,progress,sizes)
    reference_sizes=[size-base.HEADER.size for size in sizes]
    total=sum(cells(h) for _,h in entries)
    job=partial.parent
    source=hashlib.sha256()
    for _,h in entries:source.update(base.HEADER.pack(*h))
    token=job/'prisme.source'
    signature=source.hexdigest()
    if token.is_file():
        base.require(token.read_text('ascii')==signature,
                     'Prisme : source différente, progression conservée')
    else:
        base.require(not partial.exists() or partial.stat().st_size==0,
                     'Prisme : signature absente, progression conservée')
        base.publish(token,signature)
    count=len(entries)
    offsets=[]
    with partial.open('r+b' if partial.exists() else 'w+b') as out, \
            ThreadPoolExecutor(max_workers=1,thread_name_prefix='Prisme-Z3') as pool:
        done=resume(out,entries,offsets,progress)
        completed=sum(cells(h) for _,h in entries[:done])
        at=FIRST+sum(reference_sizes[:done])
        # Original P4 has a single degree.part. Move only a matching
        # checkpoint, on the same volume, with no copying or truncation.
        legacy=job/'degree.part'
        if done<count and legacy.is_file():
            h=entries[done][1]
            with legacy.open('rb') as f:match=f.read(base.HEADER.size)==base.HEADER.pack(*h)
            if match and not slot(job,h).exists():legacy.rename(slot(job,h))
        def submit(i,offset):
            if i<count:
                return pool.submit(prepare,reader,end,entries[i],partial.parents[3],
                                   signature,offset,reference_sizes[i],restore,encoder)
        future=submit(done,at)
        for i in range(done,count):
            h=entries[i][1]
            start=time.perf_counter()
            raw,labels,keys=future.result()
            wait=time.perf_counter()-start
            encoder.batches=encoder.advanced=0
            encoder.batch_time=0.
            at+=reference_sizes[i]
            future=submit(i+1,at)
            def borrow():
                return spare(job,entries[i+1][1],future) if future else ((),None)
            reused=keys is None
            def status():
                device=getattr(getattr(pack,'__self__',None),'name','CUDA')
                return device+(' · réemploi Courbes324' if reused else '')
            def report(j):
                progress('PACK',i,count,completed+j,total,
                         dict(block=j,blocks=cells(h),
                              gpu=status(),batch=getattr(encoder,'running',0),
                              validating=not reused and not getattr(encoder,'checked',True)))
            report(0)
            if not reused:
                raw=degree(job,h,encoder,report,raw,keys,borrow)
            heights=pack(raw)
            valid=restore.verify(heights,len(heights),raw,cells(h))
            base.require(len(heights)<=len(raw) and valid,
                         'Prisme : les paquets diffèrent de Courbes324')
            offsets.append(out.tell()-wd.PREFIX.size)
            out.write(crc_record(h,heights,labels));out.write(heights);out.write(labels)
            sync(out)
            slot(job,h).unlink(missing_ok=True)
            completed+=cells(h)
            saved=at-out.tell()
            print(f'Prisme {h[1]}/{h[2]} blocks={cells(h)} r4={int(reused)} '
                  f'batches={encoder.batches} ahead={encoder.advanced} '
                  f'wait_s={wait:.4f} batch_s={encoder.batch_time:.4f} '
                  f'wall_s={time.perf_counter()-start:.4f}',flush=True)
            progress('PACK',i+1,count,completed,total,
                     dict(gpu=status()+f' · {saved/1e6:.2f} Mo économisés',validating=False))
        finish(out,entries,offsets,progress)
        base.require(out.tell()<=FIRST+sum(sizes)+wd.DIRECTORY.size+base.END.size,
                     'Prisme : dépassement de la taille de référence')

def build(reader,partial,progress):
    libraries(partial.parent)
    from search324 import Encoder
    from z3 import Source
    from cuda324 import GPU
    image=ptx(partial.parents[3])
    encoder=Encoder(image)
    storage=GPU(image,storage=True)
    try:
        bake(reader,partial,progress,encoder,Source(partial.parent),storage.pack)
    finally:
        try:encoder.close()
        finally:storage.close()
