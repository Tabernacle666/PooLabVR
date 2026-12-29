"""Use a local build of World50SpatialPack. No network or game files required."""
from pathlib import Path
import math
import tempfile
import sys
import zlib
import world50_spatial as s

def fixture(lat,lon):
    w=math.ceil(math.pi*6371000/180*math.cos(math.radians(max(lat,-lat-1)))/50)
    index=bytearray()
    body=bytearray()
    for y in range(0,s.ROWS,128):
        for x in range(0,w,128):
            n=min(128,w-x)*min(128,s.ROWS-y)
            label=bytes([1+x%3])
            if x==0 and y==0:
                # literal zero-bit plane. The original wins on size.
                a=bytes([5,0])
            elif (x+y)%256:
                a=bytes([6])+zlib.compress(bytes(2*n),level=0,wbits=-15)
            else:
                a=bytes([7])+zlib.compress(bytes(2*n),level=0,wbits=-15)
            index.extend(s.ENTRY.pack(len(body),len(a),1,zlib.crc32(a+label)))
            body.extend(a+label)
    index.extend(body)
    return s.HEADER.pack(s.Z3,lat,lon,w,s.ROWS,0,128,len(index),s.digest(index))+index

def test(root,dll):
    source=root/'source.gpu'
    data=fixture(89,45)+fixture(-89,-54)
    data+=s.END.pack(b'W50READY',2,len(data))
    source.write_bytes(data)
    cache=root/'lean'
    cache.mkdir()
    def halt(phase):
        def cb(stage,k,*_):
            if stage==phase and k:raise InterruptedError
        try:s.build(source,cache,dll,cb)
        except InterruptedError:return
        raise AssertionError('no interruption')
    halt('COPY')
    with (cache/'reference.part').open('ab') as f:f.write(b'torn record')
    halt('PACK')
    with (cache/'spatial.part').open('ab') as f:f.write(b'torn record')
    def quiet(*args):pass
    with s.shared(source) as other:
        s.build(source,cache,dll,quiet)
        assert other.read()==data
    assert source.read_bytes()==(cache/'world50.gpu').read_bytes()==data
    result=cache/'world50-spatial.gpu'
    s.verify(result,s.SPATIAL)
    assert result.stat().st_size<len(data)
    original_time=result.stat().st_mtime_ns
    s.build(source,cache,dll,quiet)
    assert result.stat().st_mtime_ns==original_time
    corrupted=bytearray(data)
    corrupted[s.HEADER.size+10]^=1
    broken=root/'broken.gpu'
    broken.write_bytes(corrupted)
    rejected=root/'bad'
    rejected.mkdir()
    try:s.build(broken,rejected,dll,quiet)
    except ValueError:pass
    else:raise AssertionError('accepted corrupt input')
    assert not (rejected/'world50.gpu').exists()
    print('shared access, copy, torn records, resume, no rewrite, SHA failure OK')
    (cache/'spatial.path').write_text(str(cache.resolve()),encoding='utf8')

if __name__=='__main__':
    if len(sys.argv)>2:
        test(Path(sys.argv[2]),Path(sys.argv[1]))
    else:
        with tempfile.TemporaryDirectory() as root:test(Path(root),Path(sys.argv[1]))
