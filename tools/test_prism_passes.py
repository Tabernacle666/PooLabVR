"""Deterministic tests for the live scheduler. CUDA dispatches use a stand-in."""
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch
import io
import json
import struct
import sys
import threading
import numpy as np
import world50_jobs as jobs
import world50_spatial as base
import world50_spatial_window as ui
from test_world50_spatial import fixture
sys.path.insert(0,str(base.ROOT/'tools/world50_variants/prisme'))
import live, compact, search324, z3

def paused_snapshot(root):
    n=26450
    (root/'coverage').write_bytes(bytes([1])*n+bytes(64800-n))
    (root/'index').write_bytes(b''.join(live.NOTICE.pack(i,1,0) for i in range(n))+
        b''.join(live.NOTICE.pack(i,3,0) for i in range(625))+b'torn')
    assert ui.retained(root)==(26450,625,26450)
    assert '100 %' in ui.caption('Ondes',n,n)
    assert '2,36 %' in ui.caption('Affinage',625,n)
    assert '100 %' not in ui.caption('Affinage',n-1,n)
    timer=ui.PassTimer()
    assert timer.estimate(dict(pass_id='wave',preview_left=90),1.) is None
    assert timer.estimate(dict(pass_id='wave',preview_left=60),11.)==20
    assert timer.estimate(dict(pass_id='exact',gpu_time=9.,searched=30,preview_left=0,
                               validating=False,remaining=200),12.)==60
    assert timer.estimate(dict(pass_id='wave',preview_left=40),40.) is None
    flag=root/'paused'
    ticket=root/'prism.pending'
    ticket.write_text(json.dumps(dict(tree=jobs.FIRST_LIVE)))
    with patch.object(jobs,'stop_command') as stop:
        with patch.object(jobs.os,'name','nt'):
            assert jobs.replace_worker(root,root,ticket,'next')
        stop.assert_called_once_with(root,['resume'],None)
        stop.reset_mock()
        ticket.write_text(json.dumps(dict(tree=jobs.TWO_PASS)))
        flag.touch()
        assert not jobs.replace_worker(root,root,ticket,jobs.TWO_PASS)
        with patch.object(jobs.os,'name','nt'):
            assert jobs.replace_worker(root,root,ticket,'next')
        stop.assert_called_once_with(root,['resume'],flag)
        assert flag.exists() and ui.retained(root)==(26450,625,26450)
    print('Paused handoff, 100% coverage / 2.36% refinement, independent estimates OK')

def concurrent(root):
    # 2x256 unique grids and a deterministic 36-lane device. The second Z3
    # preparation must run while CUDA is in flight. Never wait in production.
    n=256
    payload=fixture(0,0)+fixture(0,1)
    source=io.BytesIO(payload+base.END.pack(b'W50READY',2,len(payload)))
    started=threading.Event()
    restored=threading.Event()
    main=threading.get_ident()
    class Pool(live.ThreadPoolExecutor):
        def submit(self,fn,item):
            future=super().submit(fn,item)
            if item==(90*360+181,live.FINAL):
                future.add_done_callback(lambda _:restored.set())
            return future
    class Restore:
        calls=0
        def __call__(self,h,data):
            assert threading.get_ident()!=main
            self.calls+=1
            if self.calls==12:assert started.wait(20)
            z=np.empty((h[4],h[3]),'<i2')
            for j in range(n):
                y,x=divmod(j,16)
                z[144*y:144*y+144,144*x:144*x+144]=j+n*h[2]
                z[144*y,144*x]=-1
            return z,z3.labels_of(h,data)
        def verify(self,packed,size,raw,count):
            return compact.expand(packed,count)==raw
    class Device:
        capacity=36
        name='mock'
        batches=[]
        pack=staticmethod(compact.pack)
        def challenge(self,stage,grids,prior,dims,reference):
            raw=reference if stage=='exact' else prior
            return [raw[i:i+324] for i in range(0,len(raw),324)],np.zeros((len(grids),4))
        def run(self,grids,tick):
            assert threading.get_ident()==main
            if not self.batches:
                started.set()
                assert restored.wait(20)
            self.batches.append(len(grids))
            return [struct.pack('<f',float(z[0,1]))+compact.END*80 for z in grids]
    encoder=search324.Encoder(None)
    device=encoder.device=Device()
    encoder.checked=True
    reports=[]
    def report(stage,n,total,pos,limit,d=None):
        if stage=='PACK':
            assert (n,total)==(pos,limit)
            reports.append((d['pass_id'],n,total))
    with patch.object(live,'ThreadPoolExecutor',Pool):
        size=live.work(source,root,report,encoder,Restore(),device)
    assert list(dict.fromkeys(x[0] for x in reports))==['wave','bell','line','arc','adjust','exact']
    assert ('wave',2,2) in reports and ('exact',0,2) in reports and ('exact',2,2) in reports
    assert len(device.batches)==15 and sum(device.batches)==512 and encoder.advanced==32
    assert (root/'verified').read_text().startswith(f'2 {size} ')
    entries,_=live.catalog(source,lambda *args:None)
    jobs_by_key={live.key(h):(p,h) for p,h in entries}
    latest=live.notices(root,jobs_by_key)
    for k,(_,h) in jobs_by_key.items():
        blob,_,_=live.checked(root,h,*latest[k])
        actual=np.frombuffer(compact.expand(blob,n),'<f4')[::81]
        assert np.array_equal(actual,np.arange(n)+n*h[2])
    print('Overlapped prepare, 512/512 coordinates, 15 dispatches instead of 16 OK')
    # Detect a post-publication fault; recover only the broken degree.
    broken=live.path(root,min(latest),3)
    saved=broken.read_bytes()
    broken.write_bytes(saved[:-1])
    try:live.verify_final(root,jobs_by_key,report)
    except ValueError:pass
    else:raise AssertionError('truncated degree accepted')
    keep=live.path(root,max(latest),3)
    stamp=keep.stat().st_mtime_ns
    restore=Restore()
    assert live.work(source,root,report,encoder,restore,device)==size
    assert restore.calls==6 and keep.stat().st_mtime_ns==stamp and broken.read_bytes()==saved
    print('CRC readback and selective repair without rewriting the intact tile OK')

def flat(root):
    # Flat grids can have different means. Exercise both indexed P4 and
    # one constant for the entire degree, across an interrupted first pass.
    for i in range(2):
        job=root/str(i)
        job.mkdir()
        raw=fixture(89,i)
        h=base.HEADER.unpack_from(raw)
        src=io.BytesIO(raw+base.END.pack(b'W50READY',1,len(raw)))
        class Flat:
            name='stand-in'
            calls=0
            pack=staticmethod(compact.pack)
            def __call__(self,h,data):
                self.calls+=1
                z=np.broadcast_to((np.arange(h[4],dtype='<i2')//144*i-23)[:,None],(h[4],h[3]))
                return z,z3.labels_of(h,data)
            def verify(self,packed,n,raw,count):
                return compact.expand(packed,count)==raw
        mock=Flat()
        encoder=search324.Encoder(None)
        def pause(stage,n,total,pos,limit,d=None):
            if stage=='PACK' and d['preview']==1:raise InterruptedError
        try:live.work(src,job,pause,encoder,mock,mock)
        except InterruptedError:pass
        else:raise AssertionError('missing wave boundary')
        wave=live.path(job,live.key(h),live.WAVE).read_bytes()
        live.work(src,job,lambda *args:None,encoder,mock,mock)
        assert mock.calls==1 and encoder.device is None
        assert live.path(job,live.key(h),live.FINAL).read_bytes()==wave
    print('Constant grids, indexed and uniform, unchanged without second restore OK')

def validate_redirect():
    class Failed:
        closed=False
        def close(self):self.closed=True
    failed=Failed()
    e=search324.Encoder(None)
    with patch.object(search324,'GPU',return_value=failed):
        try:e.open(lambda:(_ for _ in ()).throw(InterruptedError()))
        except InterruptedError:pass
        else:raise AssertionError('interrupted calibration accepted')
    assert failed.closed and e.device is None and not e.checked
    print('No unchecked CUDA device on interrupted calibration OK')

def techniques(root):
    from prism_dashboard import Atlas, counts, RANK
    assert tuple(live.RANK)==RANK
    old=bytearray([0,1,4,5,6,7,2,3])
    assert counts(old)==(7,6,5,4,3,1)
    atlas=Atlas()
    atlas.set(0,6)
    assert atlas.data[179*360*3:179*360*3+3]==atlas.palette[6]
    atlas.set(179*360+359,1)
    assert atlas.data[359*3:360*3]==atlas.palette[1]
    assert len(atlas.ppm().split(b'\n',3)[3])==360*180*3
    source=fixture(89,90)
    h=base.HEADER.unpack_from(source)
    k=live.key(h)
    q=live.Queue([(0,h)])
    state=dict(seconds=1,pixels=1,before=2,after=1)
    for stage,before,after,mask in [(live.BELL,8,9,[1,3,1]),(live.LINE,9,10,[3,1,1]),(live.ARC,10,11,[1,1,1])]:
        q.crc[k]=after
        q.record(root,k,stage,before,mask,state)
    q2=live.Queue([(0,h)])
    q2.crc[k]=11
    with (root/'yield').open('ab') as f:f.write(b'incomplete')
    q2.rates(root)
    assert q2.history[k]==q.history[k] and q2.rate[k]==1
    calls=[]
    class Device:
        def challenge(self,stage,grids,prior,dims):
            calls.append((stage,list(grids)))
            return [prior[i:i+324] for i in range(0,len(prior),324)],np.zeros((len(grids),4))
    packets=[bytes(324)]*3
    live.revisit(Device(),q2.history[k],[0,1,2],np.arange(3),[(144,144)]*3,
                 bytes(3*324),packets,np.zeros((3,4)))
    assert calls==[('bell',[0])] # 0 changed after bell, 1 and 2 did not
    # A cancelled pass retains losers too. It must not search the same block
    # again when the incumbent CRC still matches.
    class Encoder:
        checked=True
        capacity=1
        running=0
        def __init__(self):self.device=self
        def challenge(self,name,grids,prior,dims,ref):
            calls.append(int(grids[0,0,0]))
            return [prior],np.zeros((1,4))
    calls.clear()
    enc=Encoder()
    grids=[np.full((144,144),i,dtype='<i2').tobytes() for i in range(live.cells(h))]
    stats=dict(seconds=0,pixels=0,before=0,after=0,won=0,tested=0)
    def stop(n):
        if n==2:raise InterruptedError
    def run(tick):
        return live.advance(root,h,live.BELL,11,grids,bytes(324*len(grids)),None,enc,tick,stats)
    try:run(stop)
    except InterruptedError:pass
    else:raise AssertionError('missed pause')
    assert run(lambda *_:None)==bytes(324*len(grids)) and calls==list(range(len(grids)))
    print('Atlas, inherited levels, yield journal, selective reactivation and loser checkpoints OK')

def kernels():
    from cuda324 import GPU
    class Probe(GPU):
        def __init__(self):pass
        capacity=36
        axes=('columns','rows')
        def launch(self,name,x,y=1,z=1,arg=None):
            ops.append((name,x,y,z,arg))
    gpu=Probe()
    for n in range(1,37):
        for stage,first,end in [('line',0,720),('arc',720,1296)]:
            ops=[]
            gpu.offers(stage,n)
            assert [k for name,x,y,z,a in ops if name=='columns' for k in range(a*16,a*16+z)]==list(range(first,end))
            assert all(y*z<=36*16 for name,x,y,z,a in ops if name=='columns')
            assert not any(op[0]=='separated' for op in ops)
    ops=[]
    gpu.offers('bell',36)
    assert not any(op[0] in ('columns','rows','forwardX','forwardY') for op in ops)
    assert sum(op[0]=='commitWord' for op in ops)==80
    assert sum(op[0]=='removeBellSlot' for op in ops)==80
    ops=[]
    gpu.offers('adjust',36)
    assert sum(op[0]=='adjust' for op in ops)==400 and sum(op[0]=='assess' for op in ops)==5
    print('Independent CUDA graphs, 720 lines and 576 arcs, 1 to 36 lanes OK')

if __name__=='__main__':
    kernels()
    with TemporaryDirectory() as d:techniques(Path(d))
    validate_redirect()
    with TemporaryDirectory() as d:paused_snapshot(Path(d))
    with TemporaryDirectory() as d:flat(Path(d))
    with TemporaryDirectory() as d:concurrent(Path(d))
