"""Offline Strates container / restart / cycling regression with mocked GPU output."""
import os
from pathlib import Path
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
import world50_spatial as base
import world50_jobs as jobs
from test_world50_spatial import fixture

sys.path.insert(0, str(base.ROOT / 'tools/world50_variants/strates'))
import build as variant

class Fixture:
    device = 'test-only'
    calls = []
    def __init__(self, job):
        self.job = job

    def __call__(self, h, data):
        self.calls.append(h[1:3])
        if h[1]:
            return struct.pack('<f', -7.)
        pages, header, _ = variant.layout(*h[3:5])
        out = bytearray(4*header)
        struct.pack_into('<fff', out, 0, 12.5, 13., 1.)
        struct.pack_into(f'<{pages+1}I', out, 4*(header-pages-1), *range(len(out), len(out)+pages+1))
        return bytes(out)+bytes(i%16 for i in range(pages))

def run(root):
    source = root / 'world50.gpu'
    (root / 'world50.directory').write_text(str(root), encoding='utf-8')
    coords = [(89,179),(-89,-180),(0,0)]
    data = b''.join(fixture(*p) for p in coords)
    original = data + base.END.pack(b'W50READY',len(coords),len(data))
    source.write_bytes(original)
    job = root / 'jobs/strates/testing'
    job.mkdir(parents=True)
    partial = job / 'output.part'
    def produce(signal):
        with source.open('rb') as f:
            variant.bake(f,partial,signal,Fixture)
    def interrupt(stage,n,*args):
        if stage=='PACK' and n==1:
            raise InterruptedError
    def ignore(*args):pass
    Fixture.calls.clear()
    try:produce(interrupt)
    except InterruptedError:pass
    else:raise AssertionError('missed checkpoint')
    assert Fixture.calls == coords[:1]
    with partial.open('ab') as f:f.write(b'torn record')
    produce(ignore)
    assert Fixture.calls == coords
    good = partial.read_bytes()
    jobs.check_candidate(source,partial,ignore)
    produce(ignore)
    assert partial.read_bytes()==good and Fixture.calls==coords
    assert original==source.read_bytes()
    # Reject untrusted partial content and incorrect coverage before publication.
    for pos in (variant.FIRST+variant.RECORD.size, -base.END.size-5):
        bad=bytearray(good)
        bad[pos]^=1
        partial.write_bytes(bad)
        try:jobs.check_candidate(source,partial,ignore)
        except ValueError:pass
        else:raise AssertionError('corrupted archive accepted')
    partial.write_bytes(good[:-base.END.size])
    produce(ignore)
    assert partial.read_bytes()==good and Fixture.calls==coords
    path=root/'variants/strates/0123456789/Strates.gpu'
    path.parent.mkdir(parents=True)
    partial.rename(path)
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
    print('Torn degree, resume, CRC, interrupted footer and preserved reference OK')

if __name__=='__main__':
    with TemporaryDirectory() as d:run(Path(d))
