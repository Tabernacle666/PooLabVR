"""Prisme offline regression. No GPU required. Test packets stand in for the GPU."""
from pathlib import Path
import hashlib
from unittest.mock import patch
from concurrent.futures import Future
import threading
import os
import random
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
import zlib
import world50_jobs as jobs
import world50_spatial as base
from test_world50_spatial import fixture

sys.path.insert(0,str(base.ROOT/'tools/world50_variants/prisme'))
import build as variant
import compact
import cuda324
import search324
import z3
import numpy as np

def fft_tests():
    # Timing and equality are independent for the two axes. A mismatch
    # on the first axis also invalidates the corresponding row comparison.
    original,local,gather=cuda324.FFT_PATHS
    cost=dict(columns=3,rows=3,columnsLocal=1,rowsLocal=2,columnsGather=2,rowsGather=1)
    assert cuda324.select_fft(cost,0)==(local[0],gather[1])
    assert cuda324.select_fft(cost,1)==original
    assert cuda324.select_fft(cost,2)==gather
    assert cuda324.select_fft(cost,8)==local
    assert cuda324.select_fft(cost,4|16)==(local[0],original[1])
    assert cuda324.select_fft(dict.fromkeys(cost,1),0)==original
    # Exercise the real event / dispatch ordering without a driver.
    import ctypes as ct
    class Probe(cuda324.GPU):
        def __init__(self):
            self.capacity=36
            self.stream,self.completion=None,object()
            self.src=self.failure=None
            self.cuda=self
            self.paired=True
            self.clock=0
            self.checks=[]
            self.graph=[]
        def copy(self,dst,arr):
            assert arr.shape==(36,144,144)
        def call(self,name,*args):
            if name=='cuEventRecord' and args[0]!=self.completion:args[0].stamp=self.clock
            if name=='cuEventElapsedTime':
                ptr,a,b=args
                ptr._obj.value=b.stamp-a.stamp
            if name=='cuMemcpyDtoH_v2':ct.memset(args[0],0,args[2].value)
        def cuEventDestroy_v2(self,e):pass
        def launch(self,name,x,y=1,z=1,arg=None):
            self.clock+=cost.get(name,0)
            if name=='checkFFT':self.checks.append(arg)
            self.graph.append((name,x,y,z,arg))
    g=Probe()
    with patch('builtins.print'):
        g.tune(search324.witness(),lambda:None)
    assert sorted(g.checks)==list(range(3*81))
    assert g.axes==(local[0],gather[1])
    for count in range(1,g.capacity+1):
        g.graph.clear()
        lanes,step=cuda324.layout(g.capacity,count)
        g.search(lanes,step)
        body=g.graph[2:-5]
        assert body==[(axis,x,lanes,16*step,j) for j in range(0,81,step)
                      for axis,x in zip(g.axes,(15,18))]
    class Retry:
        axes=local
        def __init__(self,ptx):pass
        def tune(self,sample,tick):pass
        def original(self):self.axes=original
        def run(self,grids,tick):
            return [search324.WITNESS if self.axes==original else bytes(324)]
    with patch.object(search324,'GPU',Retry),patch('builtins.print'):
        e=search324.Encoder(None)
        e.open(lambda:None)
        assert e.checked and e.device.axes==original
        with patch.object(Retry,'run',return_value=[bytes(324)]):
            e=search324.Encoder(None)
            try:e.open(lambda:None)
            except ArithmeticError:pass
            else:raise AssertionError('invalid fallback passed the laboratory witness')
            assert not e.checked

def cuda_fft():
    # Optional device test using the PTX staged by the normal World50 build.
    gpu=cuda324.GPU(variant.ptx(base.CACHE))
    try:
        a=search324.witness()
        data=[a,a.T.copy(),np.flipud(a).copy(),np.full_like(a,-23)][:gpu.capacity]
        ref=gpu.run(data,lambda:None)
        assert ref[0]==search324.WITNESS
        for path in cuda324.FFT_PATHS[1:]:
            gpu.iterations.clear()
            gpu.axes=path
            assert gpu.run(data,lambda:None)==ref,path
    finally:gpu.close()

def tests():
    for cap in range(1,257):
        for count in range(1,cap+1):
            lanes,step=cuda324.layout(cap,count)
            assert count<=lanes and lanes*step<=cap and 81%step==0
    rng=random.Random(324)
    for count in (1,16,256):
        noise=rng.randbytes(324*count)
        assert compact.pack(noise)==noise
        for n in range(81):
            prefix=rng.randbytes(4+4*n)
            raw=(prefix+compact.END*(80-n))*count
            blob=compact.pack(raw)
            assert len(blob)<=len(raw) and compact.expand(blob,count)==raw
    class Device:
        capacity=2
        calls=0
        def run(self,grids,tick):
            self.calls+=len(grids)
            return [a.tobytes()[:324] for a in grids]
    e=search324.Encoder(None)
    e.device=Device()
    a=search324.witness()
    grids=[a,a.copy(),a*0,-a,a]
    assert list(e.many(grids,lambda:None))==[a.tobytes()[:324]]*2+[bytes(4)+compact.END*80,
                                                                  (-a).tobytes()[:324],a.tobytes()[:324]]
    assert e.device.calls==2

def pipeline(root):
    class Device:
        capacity=36
        calls=[]
        def run(self,grids,tick):
            self.calls.append(len(grids))
            return [a.tobytes()[:324] for a in grids]
    e=search324.Encoder(None)
    e.device=Device()
    # Test ragged borders, uniform and repeated grids against the original
    # edge-padding rule and a deterministic stand-in for device.run.
    for h,w in ((1,1),(143,150),(144,144),(2224,39),(2224,2224)):
        z=np.random.default_rng(w).integers(-3000,3000,(h,w),dtype='<i2')
        if w>288:
            z[:144,:144]=11
            z[:144,288:432]=z[:144,144:288]
        keys=e.prepare(z)
        expected=[]
        for y in range(0,h,144):
            for x in range(0,w,144):
                a=z[y:y+144,x:x+144]
                expected.append(struct.pack('<f',a[0,0])+compact.END*80 if a.min()==a.max()
                    else np.pad(a,((0,144-len(a)),(0,144-a.shape[1])),mode='edge').tobytes())
        assert expected==keys
        assert list(e.prepared(keys,lambda:None))==[k[:324] for k in keys]
    a=[struct.pack('<I',i)+bytes(144*144*2-4) for i in range(256)]
    b=[struct.pack('<I',i+256)+bytes(144*144*2-4) for i in range(256)]
    f=Future()
    assert variant.spare(root,None,f)==((),None)
    f.set_result((b'',b'',b))
    h=base.HEADER.unpack_from(fixture(0,0))
    e.device.calls.clear()
    out=list(e.prepared(a,lambda:None,lambda:variant.spare(root,h,f)))
    assert out==[k[:324] for k in a]
    path=variant.slot(root,h)
    assert path.stat().st_size==base.HEADER.size+32*variant.PACKET.size
    with path.open('ab') as fp:fp.write(b'torn')
    tail=variant.degree(root,h,e,lambda j:None,b'',b,None)
    assert tail==b''.join(k[:324] for k in b)
    assert e.device.calls==[36]*14+[8]
    path.unlink()
    print('Two 256-block degrees, 15 launches instead of 16, 32 prefetched packets restored')

def run(root,packets):
    def quiet(*args):pass
    source=root/'world50.gpu'
    (root/'world50.directory').write_text(str(root),encoding='utf-8')
    data=b''.join(fixture(*p) for p in [(89,179),(-89,-180),(0,0)])
    original=data+base.END.pack(b'W50READY',3,len(data))
    source.write_bytes(original)
    job=root/'jobs/prisme/testing'
    job.mkdir(parents=True)
    partial=job/'output.part'
    other=root/'jobs/courbes324'/variant.REFERENCE
    other.mkdir(parents=True)
    old=root/('variant-strates-'+jobs.RETIRED_STRATES+'.pending')
    old.touch()
    active=root/('variant-courbes324-'+variant.REFERENCE+'.pending')
    active.touch()
    jobs.cancel_retired(root,root)
    assert not old.exists() and not active.exists()
    with source.open('rb') as f:entries,end=variant.catalog(f,quiet)
    signature=hashlib.sha256(b''.join(base.HEADER.pack(*h) for _,h in entries)).hexdigest()
    (other/'courbes.source').write_text(signature,'ascii')
    r4=other/'output.part'
    raw=[]
    offsets=[]
    with source.open('rb') as f,r4.open('w+b') as out:
        out.write(bytes(variant.FIRST))
        for i,(_,h) in enumerate(entries):
            _,tile=base.read_tile(f,base.Z3,end)
            cover=z3.labels_of(h,tile)
            flat=struct.pack('<f',-7.)+compact.END*80
            pieces=[flat if i==0 or (i==2 and j%3==0) else
                    struct.pack('<f',float(j))+packets[j%len(packets)][4:]
                    for j in range(variant.cells(h))]
            raw.append(pieces)
            heights=b''.join(pieces)
            offsets.append(out.tell()-variant.wd.PREFIX.size)
            out.write(variant.crc_record(h,heights,cover)+heights+cover)
        magic=variant.MAGIC
        variant.MAGIC=b'OASW50R4'
        variant.finish(out,entries,offsets,quiet)
        variant.MAGIC=magic
    reference=r4.read_bytes()
    # One complete degree, a torn record and one flushed packet.
    r4.write_bytes(reference[:offsets[1]+variant.wd.PREFIX.size+variant.RECORD.size+1])
    stamp=base.HEADER.pack(*entries[1][1])
    seed=raw[1][0]
    (other/'degree.part').write_bytes(stamp+variant.PACKET.pack(seed,zlib.crc32(seed))+b'torn')
    calls=[]
    main=threading.get_ident()
    ready=threading.Event()
    class Mock:
        def prepare(self,z):
            assert threading.get_ident()!=main
            result=[z[y:y+144,x:x+144] for y in range(0,len(z),144) for x in range(0,z.shape[1],144)]
            if z[0,0]==2:ready.set()
            return result
        def prepared(self,grids,tick,borrow):
            assert threading.get_ident()==main
            assert ready.wait(10)  # the next degree is prepared during this one
            for grid in grids:
                tick()
                i,j=map(int,grid[0,:2])
                calls.append((i,j))
                yield raw[i][j]
    def restore(h,data):
        i=next(i for i,(_,v) in enumerate(entries) if v==h)
        w,height=h[3:5]
        z=np.zeros((height,w),dtype='<i2')
        for j in range(variant.cells(h)):
            row,col=divmod(j,(w+143)//144)
            z[row*144,col*144:col*144+2]=i,j
        return z,z3.labels_of(h,data)
    restore.verify=lambda blob,n,src,count:n==len(blob) and compact.expand(blob,count)==src
    def bake(progress):
        with source.open('rb') as f:variant.bake(f,partial,progress,Mock(),restore,compact.pack)
    def stop(stage,n,total,pos,limit,details=None):
        if stage=='PACK' and n==1 and (details or {}).get('block')==3:raise InterruptedError
    try:bake(stop)
    except InterruptedError:pass
    else:raise AssertionError('missing checkpoint')
    assert calls==[(1,1),(1,2)]
    # Simulate the exact file names and interrupted final packet of the first P4 release.
    variant.slot(job,entries[1][1]).rename(job/'degree.part')
    with (job/'degree.part').open('ab') as f:f.write(b'torn')
    with partial.open('ab') as f:f.write(b'torn')
    bake(quiet)
    assert calls==[(i,j) for i in (1,2) for j in range(int(i==1),len(raw[i]))]
    good=partial.read_bytes()
    assert not (job/'degree.part').exists()
    token=job/'prisme.source'
    token.write_text('other','ascii')
    try:bake(quiet)
    except ValueError:pass
    else:raise AssertionError('unexpected source change accepted')
    assert partial.read_bytes()==good
    token.write_text(signature,'ascii')
    assert len(good)<len(reference)
    assert source.read_bytes()==original
    jobs.check_candidate(source,partial,quiet)
    partial.write_bytes(good[:-base.END.size])
    bake(quiet)
    assert partial.read_bytes()==good
    broken=bytearray(good)
    broken[variant.FIRST+variant.RECORD.size]^=1
    partial.write_bytes(broken)
    try:jobs.check_candidate(source,partial,quiet)
    except ValueError:pass
    else:raise AssertionError('accepted corruption')
    for folder,name,content in [('courbes324/'+variant.REFERENCE,'Courbes324',reference),
                                ('prisme/0123456789','Prisme',good),
                                ('strates/'+jobs.RETIRED_STRATES,'Strates',reference)]:
        path=root/'variants'/folder/(name+'.gpu')
        path.parent.mkdir(parents=True)
        path.write_bytes(content)
    partial.unlink()
    calls.clear()
    bake(quiet)
    assert not calls and partial.read_bytes()==good
    jobs.registry(base.ROOT,root/'World50Additional.h')
    exe=root/('test.exe' if os.name=='nt' else 'test')
    src=str(Path(__file__).resolve().with_suffix('.cpp'))
    core=base.ROOT/'src/core'
    if os.name=='nt':
        cmd=['cl','/std:c++20','/EHsc','/O2','/I'+str(root),'/I'+str(core),'/Fe:'+str(exe),src]
    else:
        cmd=[os.environ.get('CXX','g++'),'-std=c++20','-O2','-pthread','-I'+str(root),
             '-I'+str(core),'-o',str(exe),src]
    subprocess.run(cmd,cwd=root,check=True)
    subprocess.run([exe,root],check=True)
    print('Prisme packing, locked recipe, partial reuse, restart, published reuse and CRC OK')

if __name__=='__main__':
    fft_tests()
    if '--cuda' in sys.argv:
        sys.argv.remove('--cuda')
        cuda_fft()
    tests()
    packets=[Path(path).read_bytes() for path in sys.argv[1:]] or [search324.WITNESS]
    with TemporaryDirectory() as d:
        pipeline(Path(d))
        run(Path(d),packets)
