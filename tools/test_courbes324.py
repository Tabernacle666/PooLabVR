"""World50 recipe integration, checkpoint and reconstruction. No user cache required."""
import struct
import sys
import tempfile
from pathlib import Path
import numpy as np
import world50_jobs as jobs
import world50_spatial as base
from test_world50_spatial import fixture
sys.path.insert(0,str(base.ROOT/'tools/world50_variants/courbes324'))
import build as recipe
import z3
import essai as lab
from search324 import Encoder

def test(folder):
    # Real Z3 layout, including an uneven final page. First verify all four Z3 modes.
    for w,h in [(1,1),(2,9),(128,128),(39,48)]:
        n=w*h
        q=np.arange(n)%256
        bits=8
        by=bytes([bits])+np.packbits(((q[None,:]>>np.arange(bits)[:,None])&1).ravel()).tobytes()
        split=q.astype('u1').tobytes()+bytes(n)
        raw=((q>>1)^-(q&1)).astype('<i2').tobytes()
        ref=z3.decode(raw,2,w,h)
        for mode,v in [(0,by),(1,by),(3,split)]:
            assert np.array_equal(z3.decode(v,(bits<<3)|mode,w,h),ref)
    source=folder/'world50.gpu'
    data=fixture(80,12)+fixture(-89,-54)
    data+=base.END.pack(b'W50READY',2,len(data))
    source.write_bytes(data)
    path=folder/'Courbes324.gpu'
    tick=lambda *a:None
    class Test:
        def __init__(self):self.calls=0
        def fit(self,z,post):
            self.calls+=1
            assert not z.any()
            post()
            # Nonintegral test page crossing both the 128 and 144 sample boundaries.
            return struct.pack('<f',12.25)+struct.pack('<I',lab.E)*80
    def build(e):
        with source.open('rb') as f:recipe.bake(f,path,tick,e)
    with source.open('rb') as f:
        rows,_=recipe.catalog(f,tick)
    total=sum(recipe.cells(h) for _,h in rows)
    first=recipe.cells(rows[0][1])
    e=Test()
    def stop(*args):
        if e.calls==first+2:raise InterruptedError()
    with source.open('rb') as f:
        try:recipe.bake(f,path,stop,e)
        except InterruptedError:pass
        else:raise AssertionError('interruption non simulée')
    with (folder/'degree.part').open('ab') as torn:torn.write(b'interrupted')
    other=Test()
    build(other)
    assert other.calls==total-first-1
    ref=path.read_bytes()
    build(other)
    assert other.calls==total-first-1 and path.read_bytes()==ref
    jobs.check_candidate(source,path,tick)
    assert source.read_bytes()==data
    enc=Encoder(None)
    block=enc.fit(np.full((23,12),-77),lambda:None)
    assert len(block)==324 and np.all(lab.decode(block)==-77)
    print('Courbes324: Z3, resume inside a degree, publication and constant grid OK')
if __name__=='__main__':
    if len(sys.argv)>1:test(Path(sys.argv[1]))
    else:
        with tempfile.TemporaryDirectory() as d:test(Path(d))
