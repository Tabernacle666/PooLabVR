"""Cross-version cancellation, checkpoint handover and ordered double buffering."""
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
    j.plan(root,cache)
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

def test_pipeline():
    class Device:
        def submit(self,tr):
            assert not hasattr(self,'pending')
            self.pending=tr
        def receive(self):
            v=self.pending
            del self.pending
            return v
        def close(self):assert not hasattr(self,'pending')
    class State:
        def __init__(self,z):
            self.tr=self.i=int(z[0,0])
            self.buf=b''
        def advance(self,peaks,scale):
            assert peaks==self.tr
            self.tr-=1
            if self.tr==0:self.buf=bytes([self.i])*324
    def done(st):return st.buf
    grids=[np.array([[i,0],[1,0]]) if i else np.zeros((2,2)) for i in (0,4,0,1,3,2,0,6,5,1)]
    encoder=search.Encoder(None)
    encoder.checked=True
    encoder.device=Device()
    encoder.scale=None
    with patch.object(search,'Pursuit',State),patch.object(search,'complete',done):
        out=list(encoder.many(grids,lambda:None))
        assert [o[0] for o in out]==[z[0,0] for z in grids]
        assert all(len(o)==324 for o in out)
    encoder.close()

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
    print('Retirement, handover, archive size, grid order OK')
