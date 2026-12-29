"""Run with the C++ host reader as the optional first argument."""
from pathlib import Path
from statistics import median, quantiles
import subprocess
import sys
import tempfile
import struct

import world50_jobs as jobs
import world50_spatial as base
import world50_dictionary as wd
from test_world50_cables import tile
from world50_variants.valjalbert import build as h1


def test_hydro(root, reader=None):
    cache = root/'world50'
    dest = cache/'variants'/'valjalbert'/'abcdef'/'world50-valjalbert.gpu'
    dest.parent.mkdir(parents=True)
    data = tile(-73)
    data += base.END.pack(b'W50READY',1,len(data))
    source = cache/'world50.gpu'
    source.write_bytes(data)
    def progress(stage, i, total, pos, limit):
        assert 0 <= i <= total and 0 <= pos <= limit
    with source.open('rb') as f:
        h1.build(f,dest,progress)
    jobs.check_candidate(source,dest,progress)
    assert data == source.read_bytes()
    content = bytearray(dest.read_bytes())
    tag,codec,size,flags,_ = wd.PREFIX.unpack_from(content)
    assert (tag,codec,flags) == (wd.MAGIC,b'OASW50H1',1)
    at = wd.PREFIX.size
    _,lat,lon,pitch,extent,n,m,water = h1.HEADER.unpack_from(content,at)
    assert 48<lat<49 and -73<lon<-72 and 0<water<m
    start = at+h1.HEADER.size
    end = start+n*h1.VERTEX.size
    vertices = list(h1.VERTEX.iter_unpack(content[start:end]))
    assert all(z==ref for x,y,d,z,ref in vertices if d<=pitch)
    for a,b,c in struct.iter_unpack('<III',content[end:at+size]):
        u,v,w = vertices[a],vertices[b],vertices[c]
        assert (v[0]-u[0])*(w[1]-u[1])>(v[1]-u[1])*(w[0]-u[0])
    lower = pitch
    while lower<extent:
        errors = [abs(ref-z) for _,_,d,z,ref in vertices if lower<d<=2*lower]
        print(f'{lower:g}–{min(2*lower,extent):.2f} m, n={len(errors)}, '
              f'median={median(errors):.3f} p90={quantiles(errors,n=10,method="inclusive")[8]:.3f}')
        lower *= 2
    content[start] ^= 1
    corrupt = root/'corrupt.part'
    corrupt.write_bytes(content)
    try:
        jobs.check_candidate(source,corrupt,progress)
    except ValueError:
        pass
    else:
        raise AssertionError('H1 CRC ignored')
    if reader:
        (root/'world50.directory').write_text(str(cache),encoding='utf8')
        subprocess.run([reader,root],check=True)


if __name__=='__main__':
    with tempfile.TemporaryDirectory() as tmp:
        test_hydro(Path(tmp),*sys.argv[1:])
