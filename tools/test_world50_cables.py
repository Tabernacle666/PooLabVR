"""Pass a compiled World50Cables library. Optionally pass the C++ reader test executable."""
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zlib

import world50_jobs as jobs
import world50_spatial as base
import world50_dictionary as wd
from world50_variants.cables import build as c1


def tile(lon):
    """Both convex and concave profiles cross ±180°. All four Z3 modes occur."""
    width = height = base.ROWS
    side = base.SIDE
    g = math.ceil(height/side)
    idx, body = bytearray(), bytearray()
    for y in range(g):
        for x in range(g):
            n = min(side, width-x*side)*min(side, height-y*side)
            # Each block is constant. Only the first coarse residual is nonzero.
            z = 1500 + round(500*math.cos(math.tau*(y-4)/g)) + 2*(x+(lon < 0)*g)
            mode = (x+y) % 4
            if mode < 2:
                planes = bytearray(1+2*n)
                planes[0] = 16
                for k in range(16):
                    if 2*z & (1 << k):
                        planes[1+k*n//8] |= 128 >> (k*n % 8)
                raw = planes
            elif mode == 2:
                raw = struct.pack('<h', z) + bytes(2*n-2)
            else:
                raw = bytes([2*z % 256])+bytes(n-1)+bytes([2*z >> 8])+bytes(n-1)
            tag = 16*8 + mode + (4 if x % 2 else 0)
            a = bytes([tag])+(raw if mode == 1 else zlib.compress(raw, wbits=-15))
            b = b'\x01' if tag & 4 else zlib.compress(b'\x01'*n, wbits=-15)
            idx.extend(base.ENTRY.pack(len(body), len(a), len(b), zlib.crc32(a+b)))
            body.extend(a+b)
    data = idx+body
    return base.HEADER.pack(base.Z3, 0, lon, width, height, 2100, side, len(data), base.digest(data))+data


def test(root, dll, reader=None):
    cache = root/'world50'
    partial = cache/'jobs'/'cables'/'test'/'output.part'
    partial.parent.mkdir(parents=True)
    source = cache/'world50.gpu'
    data = tile(179)+tile(-180)
    data += base.END.pack(b'W50READY', 2, len(data))
    source.write_bytes(data)
    c1.native(cache, dll)
    phases = []
    def pause(stage, n, total, pos, limit):
        assert 0 <= n <= total and 0 <= pos <= limit
        phases.append(stage)
        if len(phases) == 1:
            raise InterruptedError
    try:
        with source.open('rb') as f:
            c1.build(f, partial, pause)
        raise AssertionError('missed pause')
    except InterruptedError:
        pass
    with partial.with_name('stations.part').open('ab') as f:
        f.write(b'torn tail')
    with source.open('rb') as f:
        c1.build(f, partial, pause)
    assert phases[:3] == ['PACK','RESUME','PACK']
    jobs.check_candidate(source, partial, pause)
    assert source.read_bytes() == data
    result = partial.read_bytes()
    tag, codec, size, flags, _ = wd.PREFIX.unpack_from(result)
    assert (tag, codec, flags) == (wd.MAGIC, b'OASW50C1', 1)
    raw = result[wd.PREFIX.size:wd.PREFIX.size+size]
    grid = struct.unpack_from('<I', raw, 8)[0]
    arcs = list(c1.ARC.iter_unpack(raw[16:]))
    assert {a[10] for a in arcs if abs(a[0] % (360*grid)-a[1] % (360*grid)) == 360*grid-1} == {-1,1}
    assert all(a[10]*(a[9]-a[6]) >= 0 and a[3] > 0 and a[12] for a in arcs)
    good = cache/'variants'/'cables'/'abcdef'/'world50-cables.gpu'
    good.parent.mkdir(parents=True)
    partial.rename(good)
    corrupt = bytearray(result)
    corrupt[wd.PREFIX.size+16] ^= 1
    partial.write_bytes(corrupt)
    try:
        jobs.check_candidate(source, partial, pause)
        raise AssertionError('C1 CRC was ignored')
    except ValueError:
        pass
    if reader:
        (root/'world50.directory').write_text(str(cache), encoding='utf8')
        subprocess.run([reader, root], check=True)
    print(len(arcs), 'arcs, 4 Z3 modes, resume, CRC, both signs across the antimeridian OK')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp:
        test(Path(tmp), Path(sys.argv[1]), *sys.argv[2:])
