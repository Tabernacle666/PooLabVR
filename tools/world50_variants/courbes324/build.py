"""Courbes324 recipe. W50DICT1 is a mapped address space, no shared shapes."""
import hashlib
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

import world50_dictionary as wd
import world50_spatial as base

MAGIC=b'OASW50R4'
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
    folder=job.parents[3]/'courbes324-tools'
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
    image=(cache.parent/'courbes324-tools'/(key+'.ptx')).read_bytes()
    base.require(len(image)>32 and hashlib.sha256(image[32:]).digest()==image[:32],
                 'Module Courbes324 CUDA invalide')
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
            # The archive size is known before the search. The label streams
            # are copied unchanged, the height stream has a fixed budget.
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
        base.require((lat,lon)==h[1:3] and sig==h[8],'Courbes324 : autre source à la reprise')
        if n!=324*cells(h) or m>h[7] or n+m>length-out.tell():
            out.seek(at);break
        payload=out.read(n+m)
        if zlib.crc32(payload,zlib.crc32(raw[:-4]))!=crc:
            # Only the interrupted final degree can be regenerated in place.
            base.require(out.tell()==length,'Courbes324 : archive partielle corrompue')
            out.seek(at);break
        offsets.append(at-wd.PREFIX.size)
        progress('RESUME',i+1,len(entries),out.tell(),length)
    out.truncate()
    return len(offsets)

def sync(f):
    f.flush()
    os.fsync(f.fileno())

def degree(job,h,data,encoder,report):
    import z3
    z,cover=z3.unpack(h,data)
    count=cells(h)
    # A degree can take many GPU launches. Keep each finished 324-byte packet across restarts.
    stamp=base.HEADER.pack(*h)
    path=job/'degree.part'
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
        first=len(output)//324
        nx=(h[3]+SIDE-1)//SIDE
        def grids():
            for block in range(first,count):
                row,col=divmod(block,nx)
                y,x=row*SIDE,col*SIDE
                yield z[y:y+SIDE,x:x+SIDE]
        def tick():report(len(output)//324)
        def single():
            for grid in grids():
                tick()
                yield encoder.fit(grid,tick)
        packets=encoder.many(grids(),tick) if hasattr(encoder,'many') else single()
        for packet in packets:
            base.require(len(packet)==324,'Courbes324 : bloc incomplet')
            f.write(PACKET.pack(packet,zlib.crc32(packet)))
            f.flush()
            output.extend(packet)
        sync(f)
    base.require(len(output)==324*count,'Grille de relief incomplète')
    return output,cover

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

def inherit(partial,signature):
    # The failed CUDA witness stops before any non-flat GPU packet can be written.
    # Recover the completed and inherited packets it left behind. Never splice
    # different checkpoints. Only copy an idle job matching this Z3 source.
    for key in ('b59878ed11cf98acef79714878997fbf20bc42bc',
                '031f49b4506bea69866ad5fe7cad1ae360efcc93',
                '565516034be42c906293dbddcb33a7c906c22953'):
        old=partial.parent.parent/key
        if not old.is_dir():continue
        with base.owner(old,'worker') as idle:
            if not idle:continue
            token=old/'courbes.source'
            if not token.is_file() or token.read_text('ascii')!=signature:continue
            if not (old/'output.part').is_file():continue
            for name in ('output.part','degree.part'):
                src=old/name
                if src.is_file():
                    temp=partial.with_name(name+'.import')
                    shutil.copyfile(src,temp)
                    temp.replace(partial.with_name(name))
            return

def bake(reader,partial,progress,encoder):
    sizes=[]
    entries,end=catalog(reader,progress,sizes)
    final_size=FIRST+sum(sizes)+wd.DIRECTORY.size+base.END.size
    total=sum(cells(h) for _,h in entries)
    job=partial.parent
    source=hashlib.sha256()
    for _,h in entries:source.update(base.HEADER.pack(*h))
    token=job/'courbes.source'
    if not token.is_file() or token.read_text('ascii')!=source.hexdigest():
        partial.write_bytes(b'')
        (job/'degree.part').unlink(missing_ok=True)
        if not token.is_file():inherit(partial,source.hexdigest())
        base.publish(token,source.hexdigest())
    count=len(entries)
    offsets=[]
    with partial.open('r+b' if partial.exists() else 'w+b') as out:
        done=resume(out,entries,offsets,progress)
        completed=sum(cells(h) for _,h in entries[:done])
        for i in range(done,count):
            pos,h=entries[i]
            reader.seek(pos)
            header,data=base.read_tile(reader,base.Z3,end)
            base.require(h==header,'Source Z3 modifiée')
            def report(j):
                progress('PACK',i,count,completed+j,total,
                         dict(final_size=final_size,block=j,blocks=cells(h),
                              gpu=getattr(getattr(encoder,'device',None),'name',None),
                              batch=getattr(encoder,'running',0),validating=not getattr(encoder,'checked',True)))
            heights,labels=degree(job,h,data,encoder,report)
            offsets.append(out.tell()-wd.PREFIX.size)
            out.write(crc_record(h,heights,labels));out.write(heights);out.write(labels)
            sync(out)
            (job/'degree.part').unlink(missing_ok=True)
            completed+=cells(h)
            progress('PACK',i+1,count,completed,total,dict(final_size=final_size,
                     gpu=getattr(getattr(encoder,'device',None),'name',None),
                     validating=not getattr(encoder,'checked',True)))
        finish(out,entries,offsets,progress)
        base.require(out.tell()==final_size,'Taille Courbes324 incohérente')

def build(reader,partial,progress):
    libraries(partial.parent)
    from search324 import Encoder
    encoder=Encoder(ptx(partial.parents[3]))
    try:bake(reader,partial,progress,encoder)
    finally:encoder.close()
