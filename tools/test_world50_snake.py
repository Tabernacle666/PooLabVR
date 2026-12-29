"""Use the Snake, Spatial libraries and the test_world50_snake reader in that order."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zlib
import world50_jobs as jobs
import world50_spatial as base
from world50_variants.snake import build as snake
from test_world50_spatial import fixture as flat_degree


def fixture(root, exe):
    path = root/'raw'
    subprocess.run([exe, '--fixture', path], check=True)
    body = bytearray()
    idx = bytearray()
    with path.open('rb') as stream:
        for y in range(0, base.ROWS, 128):
            for x in range(0, base.ROWS, 128):
                n = min(128, base.ROWS-y)*min(128, base.ROWS-x)
                mode = (x//128+y//128) % 4
                raw = stream.read(2*n+int(mode < 2))
                tag = 128+mode+(4 if x % 256 else 0)
                a = bytes([tag])+(raw if mode == 1 else zlib.compress(raw, wbits=-15))
                b = b'\x01' if tag & 4 else zlib.compress(b'\x01'*n, wbits=-15)
                idx.extend(base.ENTRY.pack(len(body), len(a), len(b), zlib.crc32(a+b)))
                body.extend(a+b)
        assert not stream.read()
    data = bytes(idx+body)
    return [(base.HEADER.unpack(base.HEADER.pack(base.Z3, 0, lon, base.ROWS, base.ROWS,
             300, base.SIDE, len(data), base.digest(data))), data) for lon in (179, -180)]


def poles(root, library):
    cache = root/'polar'
    partial = cache/'jobs'/'snake'/'polar'/'output.part'
    partial.parent.mkdir(parents=True)
    coords = [(lat, lon) for lat in (-90, -89, 88, 89) for lon in (44, 45, 46, -136, -135, -134)]
    data = b''.join(flat_degree(*coord) for coord in coords)
    source = cache/'world50.gpu'
    source.write_bytes(data+base.END.pack(b'W50READY', len(coords), len(data)))
    snake.native(cache, library)
    with source.open('rb') as reader:
        snake.build(reader, partial, lambda *a: None)
    jobs.check_candidate(source, partial, lambda *a: None)
    print('Polar degrees, variable widths, opposite meridians and empty pages OK')


def test(root, library, spatial, exe):
    poles(root, library)
    cache = root/'world50'
    partial = cache/'jobs'/'snake'/'test'/'output.part'
    partial.parent.mkdir(parents=True)
    source = cache/'world50.gpu'
    tiles = fixture(root, exe)
    raw = b''.join(base.HEADER.pack(*v)+d for v,d in tiles)
    raw += base.END.pack(b'W50READY', 2, len(raw))
    source.write_bytes(raw)
    pack = base.packer(spatial)
    converted = b''.join(base.convert(t, pack) for t in tiles)
    (root/'spatial.part').write_bytes(converted+base.END.pack(b'W50READY', 2, len(converted)))
    snake.native(cache, library)
    phases = []

    def progress(stage, n, total, pos, limit):
        assert 0 <= pos <= limit and 0 <= n <= total
        if n:
            phases.append(stage)
        if n and len(phases) == 1:
            raise InterruptedError
    try:
        with source.open('rb') as f:
            snake.build(f, partial, progress)
        raise AssertionError('missed pause')
    except InterruptedError:
        pass
    with partial.open('ab') as f:
        f.write(b'unfinished')
    with source.open('rb') as f:
        snake.build(f, partial, progress)
    assert phases == ['PACK', 'RESUME', 'PACK']
    jobs.check_candidate(source, partial, progress)
    assert source.read_bytes() == raw
    target = cache/'variants'/'snake'/'test'/'world50snake.gpu'
    target.parent.mkdir(parents=True)
    partial.rename(target)
    bad = bytearray(target.read_bytes())
    bad[base.HEADER.size+16] ^= 1
    partial.write_bytes(bad)
    try:
        jobs.check_candidate(source, partial, progress)
        raise AssertionError('damaged directory accepted')
    except ValueError:
        pass
    (root/'world50.directory').write_text(str(cache), encoding='utf8')
    subprocess.run([exe, root], check=True)
    print('Snake bake, four Z3 modes, torn tail, resume and corruption OK')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as folder:
        test(Path(folder), *[Path(p).resolve() for p in sys.argv[1:]])
