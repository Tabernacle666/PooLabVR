"""Cross-version cancellation, checkpoint handover and ordered GPU batches."""
from pathlib import Path
import os
os.environ['OPENBLAS_NUM_THREADS']='1'
from tempfile import TemporaryDirectory
from unittest.mock import patch
import json,sys,subprocess
import numpy as np
import world50_jobs as j
import world50_spatial as s
from test_world50_spatial import fixture
sys.path.insert(0,str(s.ROOT/'tools/world50_variants/courbes324'))
import build as b
import search324 as search

def test_jobs(root):
    def git(*args):
        subprocess.run(['git','-c','user.name=test','-c','user.email=test@invalid',*args],cwd=root,check=True)
    git('init','-q')
    cache=root/'cache'
    cache.mkdir()
    for team in ('snake','courbes324','other'):
        d=root/j.RECIPES/team
        d.mkdir(parents=True)
        (d/'recipe.json').write_text(json.dumps(dict(output=team+'.gpu')))
        (d/'build.py').write_text('# archived')
        git('add','tools')
        git('commit','-qm',team)
    for t in ('snake','courbes324'):
        d=cache/'jobs'/t/j.OLD_COURBES
        d.mkdir(parents=True)
        (d/'output.part').write_bytes(b'preserve')
        ticket=cache/f'variant-{t}-{j.OLD_COURBES}.pending'
        ticket.touch()
        ticket.with_suffix('.status').touch()
    ticket=cache/f'variant-courbes324-{j.PRE_GRAPH_COURBES}.pending'
    ticket.touch()
    broken=cache/f'variant-courbes324-{j.TRANSPOSED_COURBES}.pending'
    broken.touch()
    status=broken.with_suffix('.status')
    status.write_text('ERROR 0 1 0 0')
    full=cache/f'variant-courbes324-{j.FULL_SCAN_COURBES}.pending'
    full.touch()
    j.plan(root,cache)
    assert not full.exists()
    assert not broken.exists() and not status.exists()
    assert not ticket.exists()
    assert {r['team'] for r in j.history(root)}=={'courbes324','other'}
    assert len(list(cache.glob('*.pending')))==2
    assert not list(cache.glob('variant-snake-*'))
    assert not list(cache.glob('*'+j.OLD_COURBES+'.*'))
    assert (cache/'jobs/snake'/j.OLD_COURBES/'output.part').read_bytes()==b'preserve'
    assert (cache/'jobs/courbes324'/j.OLD_COURBES/'output.part').read_bytes()==b'preserve'
    (cache/'world50.gpu').touch()
    with patch.object(j,'launch') as launch:
        j.resume(root,cache)
        assert launch.call_count==2 and 'snake' not in repr(launch.call_args_list)
    old=cache/'jobs/courbes324'/j.OLD_COURBES
    (old/'courbes.source').write_text('source')
    (old/'degree.part').write_bytes(b'in flight')
    new=old.parent/'new'
    new.mkdir()
    b.inherit(new/'output.part','other')
    assert not list(new.iterdir())
    b.inherit(new/'output.part','source')
    assert (new/'degree.part').read_bytes()==b'in flight'
    assert (new/'output.part').read_bytes()==b'preserve'
    recent=old.parent/j.TRANSPOSED_COURBES
    recent.mkdir()
    (recent/'courbes.source').write_text('source')
    (recent/'output.part').write_bytes(b'latest')
    (recent/'degree.part').write_bytes(b'latest partial')
    b.inherit(new/'output.part','source')
    assert (new/'output.part').read_bytes()==b'latest'
    assert (new/'degree.part').read_bytes()==b'latest partial'

    last=old.parent/j.FULL_SCAN_COURBES
    last.mkdir()
    (last/'courbes.source').write_text('source')
    (last/'output.part').write_bytes(b'ccdc8e')
    (last/'degree.part').write_bytes(b'partial packet')
    b.inherit(new/'output.part','source')
    assert (new/'output.part').read_bytes()==b'ccdc8e'
    assert (new/'degree.part').read_bytes()==b'partial packet'
    assert (last/'degree.part').read_bytes()==b'partial packet'

def test_pipeline():
    class Device:
        capacity=3
        def __init__(self,ptx):self.batches=[]
        def run(self,grids,tick):
            self.batches.append(len(grids))
            tick()
            assert all(g.shape==(144,144) for g in grids)
            if len(self.batches)==1:
                assert np.array_equal(grids[0],search.witness())
                return [search.WITNESS]
            return [bytes([int(g[0,0])])*324 for g in grids]
        def close(self):pass
    grids=[np.array([[i,0],[1,0]]) if i else np.zeros((2,2)) for i in (0,4,0,1,3,2,0,6,5,1)]
    encoder=search.Encoder(None)
    with patch.object(search,'GPU',Device),patch.object(search,'reference',side_effect=AssertionError):
        out=list(encoder.many(grids,lambda:None))
        assert [o[0] for o in out]==[z[0,0] for z in grids]
        assert all(len(o)==324 for o in out)
        assert encoder.device.batches==[1,3,3,1]
    encoder.close()
    with patch.object(search,'GPU') as gpu:
        packet=bytearray(search.WITNESS)
        packet[4]^=1
        gpu.return_value.run.return_value=[bytes(packet)]
        encoder=search.Encoder(None)
        try:encoder.fit(grids[1],lambda:None)
        except ArithmeticError as exc:assert 'instruction 1' in str(exc)
        else:raise AssertionError('Bad witness accepted')
        finally:encoder.close()

def test_graph():
    # Exercise the production submission sequence without a CUDA device.
    from cuda324 import GPU
    import ctypes as ct
    class Queue(GPU):
        def __init__(self):
            self.capacity=4
            self.src,self.words,self.failure='src','output','errors'
            self.iteration,self.up,self.down='iter','up','down'
            self.stream=self.completion=None
            self.calls=[]
        def copy(self,dst,arr):self.calls.append(('upload',dst,arr.shape))
        def launch(self,name,x,y=1,z=1,arg=None):self.calls.append((name,x,y,z,arg))
        def call(self,name,*args):
            self.calls.append((name,*args))
            if name=='cuMemcpyDtoH_v2':ct.memset(args[0],0,args[2].value)
    g=Queue()
    g.search()
    assert [a[-1] for a in g.calls if a[0]=='columns']==list(range(81))
    assert [a[-1] for a in g.calls if a[0]=='rows']==list(range(81))
    assert g.calls[-5:]==[('separated',9,36,9,0),('separated',9,36,9,1),
                          ('candidates',90,4,1,None),('finalists',4,4,1,None),
                          ('commitWord',4,1,1,None)]
    g.calls.clear()
    out=g.run([search.witness()]*3,lambda:None)
    assert len(out)==3 and all(len(a)==324 for a in out)
    order=[a[0] for a in g.calls]
    assert order==['upload','startGrids']+['cuGraphLaunch']*80+['residual']+['cuGraphLaunch']*5+[
        'cuEventRecord','cuEventSynchronize','cuMemcpyDtoH_v2','cuMemcpyDtoH_v2']
    assert [a[1] for a in g.calls if a[0]=='cuGraphLaunch']==['iter']*80+['up','down','up','down','up']

def test_windows():
    """Replay edge and interior changes against the dense projection."""
    from atoms import C,kernels
    from cuda324 import spans
    vectors=[C]+kernels
    windows=spans(vectors)
    z=search.witness().astype(float)
    for d,F in enumerate(vectors):
        n=len(F)
        span=windows[d,np.arange(n)//16]
        assert np.all((np.arange(144)>=span[:,0,None]) |
                      (F==0))
        assert np.all((np.arange(144)<span[:,1,None]) |
                      (F==0))
        first=np.full((n,144),np.nan)
        last=np.full((n,n),np.nan)
        r=z.copy()
        for y,Y,x,X in [(0,144,0,144),(0,1,143,144),(15,17,31,33),
                        (79,144,0,23),(42,80,82,120),(0,144,0,144)]:
            r[y:Y,x:X]*=-1
            active=(span[:,0]<Y)&(span[:,1]>y)
            cols=(span[:,0]<X)&(span[:,1]>x)
            changed=(np.arange(144)//16*16<X)&(np.arange(144)//16*16+16>x)
            dense=F@r
            first[np.ix_(active,changed)]=dense[np.ix_(active,changed)]
            assert np.array_equal(first,dense)
            ref=dense@F.T
            last[np.ix_(active,cols)]=(first@F.T)[np.ix_(active,cols)]
            assert np.array_equal(last,ref)
            # Independent host replay of the conservative bound in enclosure().
            a,b=first.astype('f'),F.T.astype('f')
            mag=abs(a)@abs(b)
            radius=4*(len(r)+2)*(mag*2**-24+np.finfo('f').tiny)
            approx=abs(a@b)
            lo=np.nextafter(approx-radius,np.float32(-np.inf))
            hi=np.nextafter(approx+radius,np.float32(np.inf))
            assert np.all(lo<=abs(ref)) and np.all(abs(ref)<=hi)
            live=hi>=max(0,lo.max())
            assert np.all(live[abs(ref)==abs(ref).max()])
            assert np.argmax(np.where(live,abs(ref),-np.inf))==np.argmax(abs(ref))

def check_axes(g):
    """Both passes on device. Check inclusion and winner for every matrix."""
    import ctypes as ct
    from atoms import C,kernels
    src=search.witness()
    for a in (src,src.T,np.zeros_like(src),np.full_like(src,-32768)):
        g.copy(g.src,np.ascontiguousarray(a))
        g.launch('startGrids',g.capacity,arg=1)
        for step in range(2):g.launch('separated',9,g.capacity*9,9,step)
        g.call('cuStreamSynchronize',g.stream)
        filters=[C]+kernels
        size=sum(len(f) for f in filters)
        data=np.empty((2,size,144),'<f8')
        g.call('cuMemcpyDtoH_v2',ct.c_void_p(data.ctypes.data),g.middle,ct.c_size_t(data.nbytes))
        r=a.astype(float)-float(np.float32(a.mean()))
        offset=0
        for F in filters:
            n=len(F)
            expected=F@r
            actual=data[0,offset:offset+n]
            u=np.finfo(float).eps
            gamma=(2*len(r)*u)/(1-2*len(r)*u)
            assert np.all(abs(actual-expected)<=gamma*(abs(F)@abs(r)))
            ref=abs(actual@F.T)
            lo,hi=data[1,offset:offset+n].view('<f4').reshape(n,144,2)[:,:n].transpose(2,0,1)
            assert np.all(lo<=ref) and np.all(ref<=hi)
            live=hi>=max(0,lo.max())
            assert np.all(live[ref==ref.max()])
            offset+=n

def test_cuda():
    from cuda324 import GPU
    g=GPU(b.ptx(s.CACHE))
    try:
        check_axes(g)
        assert g.run([search.witness()],lambda:None)==[search.WITNESS]
    finally:g.close()

def test_archive(root):
    path=root/'real'
    path.mkdir()
    source=path/'world50.gpu'
    t=fixture(89,42)
    source.write_bytes(t+s.END.pack(b'W50READY',1,len(t)))
    raw=source.read_bytes()
    output=path/'output.part'
    events=[]
    enc=search.Encoder(None)
    try:
        with source.open('rb') as f:b.bake(f,output,lambda *a:events.append(a),enc)
    finally:enc.close()
    j.check_candidate(source,output,lambda *a:None)
    assert source.read_bytes()==raw
    packs=[a for a in events if a[0]=='PACK']
    assert packs and all(a[5]['final_size']==output.stat().st_size for a in packs)
    assert packs[-1][3]==packs[-1][4] and packs[-1][1]==1

if __name__=='__main__':
    with TemporaryDirectory() as d:
        test_jobs(Path(d))
        test_archive(Path(d))
        test_pipeline()
        test_graph()
        test_windows()
    if '--cuda' in sys.argv:test_cuda()
    print('Retirement, handover, archive size, grid order OK')
