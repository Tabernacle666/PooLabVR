"""Exercise actual P4 files and runtime reader. CUDA is replaced only in this test."""
import io
import os
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory
import numpy as np
import world50_jobs as jobs
import world50_spatial as base
from test_world50_spatial import fixture
sys.path.insert(0,str(base.ROOT/'tools/world50_variants/prisme'))
import live, compact, search324, z3, essai

class Stub:
    name='mock'
    capacity=1
    def __init__(self):
        self.device=self
    def challenge(self,label,grids,prior,dims,ref):
        raw=ref if ref else prior
        return [raw],np.zeros((1,4))
    checked=True
    running=0
    prepare=staticmethod(search324.Encoder.prepare)
    pack=staticmethod(compact.pack)
    def prepared(self,keys,tick,borrow):
        for k in keys:
            tick()
            yield k if len(k)==324 else bytes(4)+compact.END*80
    def __call__(self,h,data):
        z=np.zeros((h[4],h[3]),dtype='<i2')
        z[:144,:144]=1
        z[::144,0]=2
        return z,z3.labels_of(h,data)
    def verify(self,packed,n,raw,count):
        return compact.expand(packed,count)==raw

def queue(root):
    points=[(89,90),(89,-180),(89,179)]
    body=b''.join(fixture(*c) for c in points)
    source=io.BytesIO(body+base.END.pack(b'W50READY',len(points),len(body)))
    def quiet(*a):pass
    entries,_=live.catalog(source,quiet)
    order=live.Queue(entries)
    x,y,z=order.keys
    assert order.next((89.7,179.99))==(z,1)
    order.level[z]=1
    assert order.next((89.7,179.99))==(z,live.BELL)
    order.level[z]=3
    assert order.next((89.7,179.99))==(y,1)
    assert order.next((89.7,90.))==(x,1)
    assert order.next(None)==(x,1)
    (root/'focus').write_text('89.7 179.9')
    def pause(stage,n,count,pos,total,details=None):
        if stage=='PACK' and details['pass_id']=='exact' and details.get('block')==3:raise InterruptedError
    mock=Stub()
    try:live.work(source,root,pause,mock,mock,mock)
    except InterruptedError:pass
    else:raise AssertionError('missed pause')
    assert live.path(root,z,live.NEAR).is_file()
    with (root/'index').open('ab') as f:f.write(b'torn')
    with live.slot(root,entries[2][1]).open('ab') as f:f.write(b'partial')
    size=live.work(source,root,quiet,mock,mock,mock)
    assert all(live.path(root,k,3).exists() for k in order.keys)
    assert not list(root.glob('*.part'))
    assert size==sum(p.stat().st_size for p in root.glob('*.p4'))
    assert (root/'index').stat().st_size==(len(points)*6+1)*live.NOTICE.size
    assert live.work(source,root,quiet,mock,mock,mock)==size
    print('Nearest degree, antimeridian, interrupted batch, recovery and completion OK')

def reordered_restart(root):
    raw=fixture(89,90)
    h=base.HEADER.unpack_from(raw)
    keys=[search324.Encoder.prepare(np.full((144,144),i+1,'<i2'))[0] for i in range(live.cells(h))]
    order=live.nearest(h,(89.001,90.1))
    assert order[0]==len(keys)-1
    def pause(n):
        if n==2:raise InterruptedError
    try:live.refine(root,h,keys,(89.001,90.1),Stub(),pause,None)
    except InterruptedError:pass
    else:raise AssertionError('no redirect')
    stream=live.refine(root,h,keys,(89.999,90.1),Stub(),lambda n:None,None)
    assert stream==b''.join(keys)
    print('Indexed restart from the opposite edge preserves all packet coordinates')

def reader(root):
    data=fixture(0,0)
    h=base.HEADER.unpack_from(data)
    labels=z3.labels_of(h,data[base.HEADER.size:])
    records={}
    for level,height in [(1,10),(4,14),(5,17),(6,22),(7,24),(2,28),(3,32)]:
        # Simulate several commits while the same wheel stays grounded.
        key=live.key(h)
        blob=compact.pack(search324.Encoder.prepare(np.full((144,144),height,'<i2'))[0]*live.cells(h))
        live.publish(root,h,level,blob,labels)
        records[level]=live.path(root,key,level).read_bytes()
    for level,record in records.items():live.path(root,key,level).write_bytes(record)
    log=root/'index'
    notices=log.read_bytes()
    log.write_bytes(notices[:8])
    (root/'second').write_bytes(notices[8:])
    (root/'world50.directory').write_text(str(root))
    jobs.registry(base.ROOT,root/'World50Additional.h')
    src=str(Path(__file__).with_suffix('.cpp').resolve())
    core=base.ROOT/'src/core'
    exe=root/('test.exe' if os.name=='nt' else 'test')
    if os.name=='nt':cmd=['cl','/std:c++20','/EHsc','/O2','/I'+str(root),'/I'+str(core),'/Fe:'+str(exe),src]
    else:cmd=[os.environ.get('CXX','g++'),'-std=c++20','-pthread','-O2','-I'+str(root),'-I'+str(core),'-o',str(exe),src]
    subprocess.run(cmd,cwd=root,check=True)
    subprocess.run([exe,root],check=True)

if __name__=='__main__':
    a=search324.witness()
    approx=essai.decode(live.waves(search324.Encoder.prepare(a)))
    assert np.isfinite(approx).all() and ((a-approx)**2).mean()<a.var()
    with TemporaryDirectory() as d:queue(Path(d))
    with TemporaryDirectory() as d:reordered_restart(Path(d))
    with TemporaryDirectory() as d:reader(Path(d))
