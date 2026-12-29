"""Offline conversion only. Never bootstrap the Visites downloader or own its locks."""
import ctypes as ct
import concurrent.futures as futures
import collections
import hashlib
import json
import math
import os
import shutil
import traceback
from contextlib import contextmanager
from pathlib import Path
import struct
import subprocess
import sys
import time
import zlib

ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT / '.oasis-local' / 'world50'
SOURCE = ROOT.parent / 'OASIS-PLANETE-VISITES' / '.oasis-local' / 'world50' / 'world50.gpu'
HEADER = struct.Struct('<8shhIIhHIQ')
ENTRY = struct.Struct('<IHHI')
END = struct.Struct('<8sIQ')
Z3, SPATIAL = b'OASW50Z3', b'OASW50S1'
SIDE = 128
ROWS = math.ceil(math.pi * 6371000 / 180 / 50)

def shared(path):
    if os.name != 'nt':
        return path.open('rb')
    import msvcrt
    from ctypes import wintypes as win
    create = ct.WinDLL('kernel32', use_last_error=True).CreateFileW
    create.argtypes = [win.LPCWSTR, win.DWORD, win.DWORD, ct.c_void_p,
                       win.DWORD, win.DWORD, win.HANDLE]
    create.restype = win.HANDLE
    handle = create(str(path), 0x80000000, 1 | 2 | 4, None, 3, 0x08000000, None)
    if handle == ct.c_void_p(-1).value:
        raise ct.WinError(ct.get_last_error())
    return os.fdopen(msvcrt.open_osfhandle(handle, os.O_RDONLY | os.O_BINARY), 'rb')

def publish(path, text):
    temp = path.with_name(path.name + '.new')
    temp.write_bytes(text.encode('utf-8'))
    for delay in range(10):
        try:
            temp.replace(path)
            return
        except PermissionError:
            time.sleep(.01 * (delay+1))
    temp.replace(path)

def require(condition, reason):
    if not condition:
        raise ValueError(reason)

def footer(f):
    size = f.seek(0, 2)
    require(size >= END.size + HEADER.size, 'Archive incomplète')
    f.seek(-END.size, 2)
    magic, count, offset = END.unpack(f.read(END.size))
    require(magic == b'W50READY' and count and offset == size-END.size, 'Fin absente')
    f.seek(0)
    return count, offset

def digest(data):
    return int.from_bytes(hashlib.sha256(data).digest()[:8], 'little')

def read_tile(f, magic, end):
    at = f.tell()
    header = f.read(HEADER.size)
    tag, lat, lon, w, h, peak, side, size, check = values = HEADER.unpack(header)
    angle = math.radians(max(lat, -lat-1))
    require(tag == magic and -90 <= lat < 90 and -180 <= lon < 180 and
            w == math.ceil(math.pi*6371000/180*math.cos(angle)/50) and
            h == ROWS and side == SIDE and f.tell()+size <= end, f'Tuile invalide à {at}')
    payload = f.read(size)
    require(len(payload) == size and digest(payload) == check, f'Empreinte {lat}/{lon}')
    return values, payload

def packer(path):
    fn = ct.CDLL(str(path.resolve())).SpatialPack
    fn.argtypes = [ct.c_char_p, ct.c_uint, ct.c_char_p, ct.c_uint, ct.c_uint,
                   ct.c_uint, ct.c_uint, ct.c_void_p, ct.c_uint]
    fn.restype = ct.c_int
    return fn

def convert(tile, fn):
    values, data = tile
    w,h = values[3:5]
    cols, rows = (w+127)//SIDE, (h+127)//SIDE
    size = cols*rows*ENTRY.size
    index, payload = bytearray(size), bytearray()
    cursor = 0
    dest = ct.create_string_buffer(65535)
    for i in range(cols*rows):
        off,a,b,crc = ENTRY.unpack_from(data,i*ENTRY.size)
        block = data[size+off:size+off+a+b]
        require(off == cursor and a >= 2 and b and len(block) == a+b and
                zlib.crc32(block) == crc, 'Index ou CRC du bloc')
        cursor += a+b
        mode = block[0]
        z = block[1:a] if mode & 3 == 1 else zlib.decompress(block[1:a],-15)
        labels = block[a:] if mode & 4 else zlib.decompress(block[a:],-15)
        length = fn(z,len(z),labels,len(labels),mode,
                    min(SIDE,w-(i%cols)*SIDE),min(SIDE,h-(i//cols)*SIDE),dest,min(65535,a+b))
        require(length >= 0,'Échec du contrôle aller-retour')
        if length:
            block = dest[:length]
            a,b = length,0
        ENTRY.pack_into(index,i*ENTRY.size,len(payload),a,b,zlib.crc32(block))
        payload.extend(block)
    require(cursor+size == len(data),'Données non consommées')
    index.extend(payload)
    return HEADER.pack(SPATIAL,*values[1:7],len(index),digest(index))+index

def verify(path, magic, progress=None):
    with shared(path) as f:
        count,end = footer(f)
        ids = set()
        for _ in range(count):
            v,_ = read_tile(f,magic,end)
            require(v[1:3] not in ids,'Tuile en double')
            ids.add(v[1:3])
            if progress:progress(len(ids),count,f.tell(),end)
        require(f.tell()==end,'Catalogue incomplet')

def build(source, cache, dll, report):
    original = cache/'world50.gpu'
    lean = cache/'world50-spatial.gpu'
    manifest = cache/'spatial.json'
    require(source.resolve()!=original.resolve(),'Le dossier de destination doit être distinct')
    with shared(source) as src:
        count,end = footer(src)
        signature = lambda: [str(source.resolve()),os.fstat(src.fileno()).st_size,
                             os.fstat(src.fileno()).st_mtime_ns, count]
        identity = signature()
        info = json.loads(manifest.read_text('utf8')) if manifest.exists() else {}
        if not original.exists() or not info:report('COPY',0,end,identity[1],0)
        if not info and original.exists():
            # Another team may already have put the shared reference in Lean.
            # Adopt only a byte-identical snapshot, never truncate or replace it.
            with shared(original) as local:
                for number in range(count):
                    v,payload=read_tile(src,Z3,end)
                    require(local.read(HEADER.size)==HEADER.pack(*v) and
                            local.read(len(payload))==payload,'Référence Lean différente')
                    report('COPY',src.tell(),end,identity[1],0)
                require(src.tell()==end and src.read()==local.read() and identity==signature(),
                        'Référence Lean incompatible')
            info={'source':identity}
            publish(manifest,json.dumps(info))
        if info.get('source') != identity:
            require(not any(p.exists() for p in (original,lean,cache/'spatial.part',cache/'reference.part')),
                    'Autre génération conservée dans le dossier Lean')
            publish(manifest,json.dumps({'source':identity}))
        if not original.exists():
            tmp = cache/'reference.part'
            seen = set()
            with tmp.open('a+b') as out:
                out.seek(0)
                for number in range(count):
                    v,data = read_tile(src,Z3,end)
                    require(v[1:3] not in seen, 'Tuile en double')
                    seen.add(v[1:3])
                    header=HEADER.pack(*v)
                    start=out.tell()
                    if out.read(len(header))!=header or out.read(len(data))!=data:
                        out.seek(start)
                        out.truncate()
                        out.write(header)
                        out.write(data)
                    report('COPY',src.tell(),end,identity[1],0)
                require(src.tell()==end and identity==signature(),'Source modifiée')
                out.truncate()
                out.write(END.pack(b'W50READY',count,end))
                out.flush()
                os.fsync(out.fileno())
            verify(tmp,Z3,lambda n,total,pos,end:report('CHECK',n,total,identity[1],0,pos,end))
            tmp.rename(original)
        require(original.stat().st_size==identity[1],'Référence locale incomplète')
        if lean.exists():
            with shared(lean) as finished:
                require(footer(finished)[0]==count and finished.read(8)==SPATIAL,'Format Spatial')
            if info.get('done') != lean.stat().st_size:
                size=lean.stat().st_size
                verify(lean,SPATIAL,lambda n,total,pos,end:report('CHECK',n,total,identity[1],size,pos,end))
                publish(manifest,json.dumps({'source':identity,'done':size}))
            report('READY',count,count,identity[1],lean.stat().st_size)
            return
    fn = packer(dll)
    tmp = cache/'spatial.part'
    with shared(original) as src, tmp.open('a+b') as out:
        out.seek(0)
        done=0
        # Resume at the last complete and verified tile, even after a power cut.
        partial=tmp.stat().st_size
        if partial:report('RESUME',0,count,identity[1],partial,0,partial)
        while done<count and out.tell()<partial:
            start=out.tell()
            try:
                prior,_=read_tile(out,SPATIAL,partial)
            except (ValueError,struct.error):
                out.seek(start)
                break
            v,_=read_tile(src,Z3,end)
            require(prior[1:7]==v[1:7],'Ordre de reprise')
            done+=1
            report('RESUME',done,count,identity[1],partial,out.tell(),partial)
        out.truncate()
        report('PACK',done,count,identity[1],out.tell(),src.tell(),end)
        queue=collections.deque()
        workers=os.cpu_count() or 1
        with futures.ThreadPoolExecutor(max_workers=workers) as pool:
            for issued in range(done,count):
                queue.append((pool.submit(convert,read_tile(src,Z3,end),fn),src.tell()))
                if len(queue)>=workers or issued+1==count:
                    while queue:
                        job,consumed=queue.popleft()
                        out.write(job.result())
                        done+=1
                        report('PACK',done,count,identity[1],out.tell(),consumed,end)
                        if issued+1<count:break
        require(src.tell()==end and done==count,'Catalogue de sortie incomplet')
        out.write(END.pack(b'W50READY',done,out.tell()))
        out.flush()
        os.fsync(out.fileno())
    report('CHECK',0,count,identity[1],tmp.stat().st_size)
    size=tmp.stat().st_size
    verify(tmp,SPATIAL,lambda n,total,pos,end:report('CHECK',n,total,identity[1],size,pos,end))
    tmp.rename(lean)
    publish(manifest,json.dumps({'source':identity,'done':lean.stat().st_size}))
    report('READY',count,count,identity[1],lean.stat().st_size)

@contextmanager
def owner(cache,key='spatial'):
    """A second build or Integration restart must leave the current window alone."""
    with (cache/(key+'.lock')).open('a+b') as lock:
        lock.seek(0)
        try:
            if os.name=='nt':
                import msvcrt
                msvcrt.locking(lock.fileno(),msvcrt.LK_NBLCK,1)
            else:
                import fcntl
                fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        except BlockingIOError:
            yield False
        except OSError as exc:
            import errno
            if exc.errno not in (errno.EACCES,errno.EDEADLK):raise
            yield False
        else:yield True

def run_job(cache,source,dll,checkpoint,post):
    last,phase=0.,None
    def report(stage,done,total,original,spatial,position=None,limit=None):
        nonlocal last,phase
        if stage!='READY':checkpoint()
        now=time.monotonic()
        if stage==phase and done!=total and now-last<.2:return
        last,phase=now,stage
        wrist='PACK' if stage=='RESUME' else stage
        publish(cache/'spatial.status',f'{wrist} {done} {total} {original} {spatial}\n')
        if stage!='READY':
            post(dict(stage=stage,done=done,total=total,original=original,spatial=spatial,
                      position=done if position is None else position,limit=limit or total,
                      free=shutil.disk_usage(cache).free))
    build(source,cache,dll,report)
    (cache/'spatial.paused').unlink(missing_ok=True)
    (cache/'spatial.pending').unlink(missing_ok=True)

def worker(cache):
    with owner(cache) as acquired:
        ticket=cache/'spatial.pending'
        if not acquired or not ticket.exists():return 0
        source=SOURCE
        try:
            info=json.loads(ticket.read_text('utf8'))
            source=Path(info['source'])
            key=info['dll']
            require(len(key)==64 and all(c in '0123456789abcdef' for c in key),'Identifiant Spatial')
            dll=cache/('spatial-'+key+'.dll')
            require(hashlib.sha256(dll.read_bytes()).hexdigest()==key,'DLL Spatial')
            def job(checkpoint,post):
                try:run_job(cache,source,dll,checkpoint,post)
                except Exception:
                    failure(cache,source)
                    raise
            from world50_spatial_window import SpatialWindow
            screen=SpatialWindow(cache,job)
        except Exception:
            failure(cache,source)
            raise
        return screen.run()

def failure(cache,source):
    stage='MISSING' if not source.is_file() else 'ERROR'
    publish(cache/'spatial.status',f'{stage} 0 1 0 0\n')
    publish(cache/'spatial-error.log',str(source)+'\n'+traceback.format_exc())

def schedule(cache,stage,library,source):
    stage.mkdir(parents=True,exist_ok=True)
    publish(stage/'spatial.path',str(cache.resolve()))
    with owner(cache) as acquired:
        if not acquired:return False
        # A completed candidate needs no new window on each compilation.
        if (cache/'world50-spatial.gpu').is_file() and (cache/'world50.gpu').is_file():
            try:
                info=json.loads((cache/'spatial.json').read_text('utf8'))
                stat=source.stat()
                if (info['source'][:3]==[str(source.resolve()),stat.st_size,stat.st_mtime_ns]
                    and (cache/'world50.gpu').stat().st_size==stat.st_size
                    and info['done']==(cache/'world50-spatial.gpu').stat().st_size):
                    # Recheck both footers before accepting a published generation.
                    with shared(cache/'world50.gpu') as ref,shared(cache/'world50-spatial.gpu') as result:
                        count=footer(ref)[0]
                        if count==footer(result)[0]==info['source'][3] and ref.read(8)==Z3 and result.read(8)==SPATIAL:
                            publish(cache/'spatial.status',f"READY {count} {count} {stat.st_size} {info['done']}\n")
                            (cache/'spatial.pending').unlink(missing_ok=True)
                            (cache/'spatial.paused').unlink(missing_ok=True)
                            return False
            except (OSError,KeyError,ValueError,IndexError,TypeError):pass
        # Never hold the linker's DLL open while a second build is running.
        binary=library.read_bytes()
        key=hashlib.sha256(binary).hexdigest()
        snapshot=cache/('spatial-'+key+'.dll')
        if not snapshot.exists():
            tmp=cache/('spatial-'+str(os.getpid())+'.tmp')
            tmp.write_bytes(binary)
            tmp.rename(snapshot)
        require(hashlib.sha256(snapshot.read_bytes()).hexdigest()==key,'DLL Spatial')
        publish(cache/'spatial.pending',json.dumps(dict(source=str(source.resolve()),dll=key)))
        return True

if __name__=='__main__':
    CACHE.mkdir(parents=True,exist_ok=True)
    if sys.argv[1]=='worker':
        sys.exit(worker(CACHE))
    if schedule(CACHE,Path(sys.argv[1]),Path(sys.argv[2]),Path(os.environ.get('OASIS_LEAN_SOURCE',SOURCE))):
        with (CACHE/'spatial.log').open('ab') as log:
            subprocess.Popen([sys.executable,'-E','-u',str(Path(__file__).resolve()),'worker'],
                             stdin=subprocess.DEVNULL,stdout=log,stderr=log,close_fds=True,
                             creationflags=subprocess.CREATE_NO_WINDOW|subprocess.BELOW_NORMAL_PRIORITY_CLASS)
