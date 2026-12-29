"""C1. Reduce the read-only Z3 source, then trace both signs across all degree boundaries."""
import collections
import concurrent.futures
import ctypes as ct
import hashlib
import mmap
import os
from pathlib import Path
import struct
import sys
import tempfile
import zlib

CRC = struct.Struct('<I')
ARC = struct.Struct('<IIIf6hbbBB')
EMIT = ct.CFUNCTYPE(ct.c_int, ct.c_int, ct.c_int, ct.c_void_p, ct.c_uint)


def native(cache, binary=None):
    # Keep the compiled host tool outside the tree scanned for planet data.
    # Updating a build never touches a DLL used by a suspended producer.
    folder = cache.parent / 'cable-tools'
    code = Path(__file__).with_name('bake.cpp').read_bytes().replace(b'\r\n', b'\n')
    index = folder / hashlib.sha256(code).hexdigest()
    if binary:
        folder.mkdir(parents=True, exist_ok=True)
        data = binary.read_bytes()
        key = hashlib.sha256(data).hexdigest()
        dst = folder / (key + '.dll')
        for path, content in ((dst, data), (index, key.encode('ascii'))):
            if path.is_file() and path.read_bytes() == content:
                continue
            tmp = folder / (path.name + '.' + str(os.getpid()) + '.tmp')
            tmp.write_bytes(content)
            tmp.replace(path)
        return
    key = index.read_text('ascii')
    if len(key) != 64 or not all(c in '0123456789abcdef' for c in key):
        raise ValueError('Empreinte C1 invalide')
    path = folder / (key + '.dll')
    if hashlib.sha256(path.read_bytes()).hexdigest() != key:
        raise ValueError('Outil C1 invalide')
    dll = ct.CDLL(str(path.resolve()))
    dll.CableReduce.argtypes = [ct.c_char_p, ct.c_uint, ct.c_char_p, ct.c_uint] + [ct.c_uint]*6 + [ct.c_void_p]
    dll.CableGraph.argtypes = [ct.c_void_p, ct.c_uint, ct.c_uint, EMIT]
    return dll


def reduce_tile(base, tile, grid, fn):
    header, data = tile
    w, h = header[3:5]
    side = base.SIDE
    cols, rows = ((d+side-1)//side for d in (w, h))
    index = cols*rows*base.ENTRY.size
    sums = (ct.c_uint64 * (2*grid*grid))()
    cursor = 0
    for i in range(cols*rows):
        off, a, b, crc = base.ENTRY.unpack_from(data, i*base.ENTRY.size)
        block = data[index+off:index+off+a+b]
        base.require(off == cursor and a >= 2 and b and len(block) == a+b and
                     zlib.crc32(block) == crc, 'Bloc Z3 invalide')
        mode = block[0]
        z = block[1:a] if mode & 3 == 1 else zlib.decompress(block[1:a], -15)
        cover = block[a:] if mode & 4 else zlib.decompress(block[a:], -15)
        base.require(fn(z, len(z), cover, len(cover), mode, w, h,
                        (i % cols)*side, (i//cols)*side, grid, sums), 'Décodage Z3 impossible')
        cursor += a+b
    base.require(index+cursor == len(data), 'Fin du degré Z3 invalide')
    record = base.HEADER.pack(*header) + bytes(sums)
    return record + CRC.pack(zlib.crc32(record))


def stations(base, dll, reader, records, grid, progress):
    count, end = base.footer(reader)
    stride = base.HEADER.size + 16*grid*grid + CRC.size
    headers = []
    # Each record includes the original tile digest. Resume only a verified prefix.
    while len(headers) < count:
        block = records.read(stride)
        if len(block) != stride or CRC.pack(zlib.crc32(block[:-4])) != block[-4:]:
            break
        at = reader.tell()
        raw = reader.read(base.HEADER.size)
        if raw != block[:base.HEADER.size]:
            reader.seek(at)
            break
        header = base.HEADER.unpack(raw)
        headers.append(header)
        reader.seek(header[7], 1)
        progress('RESUME', len(headers), count, reader.tell(), end)
    records.seek(stride*len(headers))
    records.truncate()
    pending = collections.deque()
    workers = os.cpu_count() or 1
    with concurrent.futures.ThreadPoolExecutor(max_workers=workers) as pool:
        while len(headers) < count:
            while len(pending) < workers and len(headers)+len(pending) < count:
                tile = base.read_tile(reader, base.Z3, end)
                pending.append((tile[0], reader.tell(), pool.submit(reduce_tile, base, tile, grid, dll.CableReduce)))
            header, offset, task = pending.popleft()
            records.write(task.result())
            records.flush()
            headers.append(header)
            progress('PACK', len(headers), count, offset, end)
    base.require(reader.tell() == end, 'Fin de référence invalide')
    return headers


def build(reader, partial, progress):
    import world50_spatial as base
    import world50_dictionary as wd
    dll = native(partial.parents[3])
    grid = (base.ROWS+base.SIDE-1)//base.SIDE
    saved = partial.with_name('stations.part')
    saved.touch(exist_ok=True)
    with saved.open('r+b') as records, tempfile.TemporaryFile(dir=partial.parent) as arcs:
        headers = stations(base, dll, reader, records, grid, progress)
        arcs.write(struct.pack('<8sII', b'CABLES01', grid, ARC.size))
        errors = []

        @EMIT
        def emit(sign, n, data, count):
            try:
                if count:
                    arcs.write(ct.string_at(data, count*ARC.size))
                # Each sign goes through three passes of 180 latitude bands.
                progress('PACK', sign*540+n, 1080, sign*540+n, 1080)
                return 1
            except BaseException as exc:
                errors.append(exc)
                return 0

        with mmap.mmap(records.fileno(), 0, access=mmap.ACCESS_COPY) as mem:
            ok = dll.CableGraph(ct.addressof(ct.c_char.from_buffer(mem)), len(headers), grid, emit)
        if errors:
            raise errors[0]
        base.require(ok, 'Construction du graphe C1 impossible')
        arcs.seek(0)
        with partial.open('w+b') as out:
            writer = wd.GlobalWriter(out, b'OASW50C1', arcs, global_placements=True)
            for header in headers:
                writer.tile(header)
            writer.finish()
    saved.unlink()


if __name__ == '__main__':
    native(Path(sys.argv[2]), Path(sys.argv[1]))
