"""Exercise both layouts through the real registry, Python publisher and C++ reader."""
from pathlib import Path
from tempfile import TemporaryDirectory
import io
import os
import shutil
import struct
import subprocess
import zlib
import world50_spatial as base
import world50_dictionary as wd
import world50_jobs as jobs
from test_world50_spatial import fixture

TEST=Path(__file__).resolve().parent/'tests/world50_dictionary'
TAG=b'OASW50T9'

def tiles(src):
    n,end=base.footer(src)
    for _ in range(n):
        v,payload=base.read_tile(src,base.Z3,end)
        count=((v[3]+127)//128)*((v[4]+127)//128)
        ids=bytearray()
        for off,a,b,crc in base.ENTRY.iter_unpack(payload[:12*count]):
            data=payload[12*count+off:12*count+off+a+b]
            assert zlib.crc32(data)==crc and b==1 and data[0]&4
            ids.append(data[-1]-1)
        yield v,ids

def example(src,out,placements):
    # All elevations in this fixture are zero. Three records serve both hemispheres.
    records=bytes([3])+b''.join(struct.pack('<hB',0,label) for label in (1,2,3))
    rows=list(tiles(src))
    if placements:records+=b''.join(ids for _,ids in rows)
    writer=wd.GlobalWriter(out,TAG,io.BytesIO(records),global_placements=placements)
    for v,ids in rows:
        payload=b''
        if not placements:
            payload=b''.join(base.ENTRY.pack(i,1,0,zlib.crc32(bytes([x]))) for i,x in enumerate(ids))+ids
        writer.tile(v,payload)
        if writer.count==1:
            out.write(b'torn')
            writer=wd.GlobalWriter.resume(out)
            assert writer.count==1
    writer.finish()

def run(root):
    core=root/'src/core'
    headers=core/'world50_codecs/global'
    headers.mkdir(parents=True)
    shutil.copyfile(TEST/'OASW50T9.h',headers/'OASW50T9.h')
    jobs.registry(root,root/'World50Additional.h')
    source=root/'world50.gpu'
    (root/'world50.directory').write_text(str(root.resolve()),encoding='utf8')
    data=bytearray()
    for i,coord in enumerate(((80,12),(-81,-161))):
        tile=fixture(*coord)
        v=base.HEADER.unpack_from(tile)
        payload=bytearray(tile[base.HEADER.size:])
        n=((v[3]+127)//128)*((v[4]+127)//128)
        for j in range(n):
            offset,a,b,_=base.ENTRY.unpack_from(payload,12*j)
            p=12*n+offset
            payload[p+a]=1+(i+j+j//4)%3
            base.ENTRY.pack_into(payload,12*j,offset,a,b,zlib.crc32(payload[p:p+a+b]))
        data+=base.HEADER.pack(*v[:-1],base.digest(payload))+payload
    source.write_bytes(data+base.END.pack(b'W50READY',2,len(data)))
    for mode in (0,1):
        path=root/f'test{mode}.gpu'
        with source.open('rb') as ref,path.open('w+b') as out:example(ref,out,mode)
        jobs.check_candidate(source,path,lambda *_:None,root)
        print('global placements' if mode else 'indexed placements',path.stat().st_size,'bytes')
    reject=root/'reject'
    reject.mkdir()
    good=(root/'test1.gpu').read_bytes()
    def invalid(name,binary):
        path=reject/name
        path.write_bytes(binary)
        try:jobs.check_candidate(source,path,lambda *_:None,root)
        except ValueError:pass
        else:raise AssertionError(name)
    for name,pos in [('signature',8),('length',23),('mode',24),('dictionary',33),
                     ('peak',-base.END.size-4-base.HEADER.size+20),('directory',-base.END.size-1)]:
        corrupt=bytearray(good)
        corrupt[pos]^=1
        invalid(name,corrupt)
    invalid('truncated',good[:-1])
    memory=io.BytesIO()
    buf=bytes(wd.CHUNK+5)
    wd.GlobalWriter(memory,TAG,buf)
    assert wd.read_dictionary(memory,len(memory.getvalue()))==(TAG,False)
    exe=root/('check.exe' if os.name=='nt' else 'check')
    args=[str(TEST/'check.cpp')]
    includes=[core,root,base.ROOT/'src/core']
    if os.name=='nt':
        command=['cl','/std:c++20','/EHsc','/O2','/Fe:'+str(exe)]+['/I'+str(p) for p in includes]
    else:
        command=[os.environ.get('CXX','g++'),'-std=c++20','-O2','-pthread','-Dnear=','-o',str(exe)]
        command+=['-I'+str(p) for p in includes]
    subprocess.run(command+args,check=True,cwd=root)
    subprocess.run([exe,root],check=True)

if __name__=='__main__':
    with TemporaryDirectory() as folder:run(Path(folder))
