"""World50Snake. Read Z3 in place, never collapse a degree to a coarser DEM."""
import collections
import concurrent.futures
import ctypes as ct
import hashlib
import mmap
import os
from pathlib import Path
import struct
import sys
import math
import zlib

MAGIC = b'OASW50N1'
WRITE = ct.CFUNCTYPE(ct.c_int, ct.c_void_p, ct.c_uint)
MARGIN = 3  # transverse profile and immediate neighbour, as in bake.cpp


class Tile(ct.Structure):
    _fields_ = [('lat', ct.c_int), ('lon', ct.c_int), ('w', ct.c_int), ('h', ct.c_int),
                ('blocks', ct.POINTER(ct.c_void_p))]


def native(cache, binary=None):
    # Keep the compiled host tool outside the tree scanned for planet data.
    # Updating a build never touches a DLL used by a suspended producer.
    folder = cache.parent / 'snake-tools'
    code = Path(__file__).with_name('bake.cpp').read_bytes().replace(b'\r\n', b'\n')
    code += Path(__file__).with_name('Format.h').read_bytes().replace(b'\r\n', b'\n')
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
        raise ValueError('Empreinte Snake invalide')
    path = folder / (key + '.dll')
    if hashlib.sha256(path.read_bytes()).hexdigest() != key:
        raise ValueError('Outil Snake invalide')
    dll = ct.CDLL(str(path.resolve()))
    dll.SnakeDecode.argtypes = [ct.c_char_p, ct.c_uint, ct.c_char_p, ct.c_uint,
                                ct.c_uint, ct.c_uint, ct.c_uint, ct.c_void_p]
    dll.SnakeBake.argtypes = [ct.POINTER(Tile), ct.c_int, ct.c_uint64, WRITE]
    return dll


def directory(base, reader, progress):
    count, end = base.footer(reader)
    entries = {}
    for i in range(count):
        raw = reader.read(base.HEADER.size)
        v = base.HEADER.unpack(raw)
        lat, lon, w, h = v[1:5]
        angle = math.radians(max(lat, -lat-1))
        base.require(v[0] == base.Z3 and -90 <= lat < 90 and -180 <= lon < 180 and
                     w == math.ceil(math.pi*6371000/180*math.cos(angle)/50) and
                     h == base.ROWS and v[6] == base.SIDE and (lat, lon) not in entries and
                     reader.tell()+v[7] <= end, 'Index Z3 invalide')
        entries[lat, lon] = (v, reader.tell())
        reader.seek(v[7], 1)
        if i % 360 == 0:
            progress('RESUME', i, count, reader.tell(), end)
    base.require(reader.tell() == end, 'Fin Z3 invalide')
    return entries, end


def neighbours(index, key):
    # First entry is the owner. Edges only are inflated from adjacent degrees.
    # +1 in latitude means that the southern edge of that neighbour is needed.
    lat, lon = key
    yield index[key], 0, 0
    for dy in (-1, 0, 1):
        for dx in (-1, 0, 1):
            if not (dx or dy):
                continue
            y, x, edge = lat+dy, lon+dx, dy
            if y < -90 or y >= 90:
                y, x, edge = lat, x+180, -dy
            other = index.get((y, (x+180) % 360-180))
            if other:
                yield other, dx, edge


def blocks(size, direction, side, margin=MARGIN):
    start = max(0, size-margin) if direction < 0 else 0
    stop = min(size, margin) if direction > 0 else size
    return range(start//side, (stop+side-1)//side)


def bake(base, dll, source, index, key):
    side, entry = base.SIDE, base.ENTRY
    views, storage = [], []
    for (v, start), dx, dy in neighbours(index, key):
        lat, lon, w, h = v[1:5]
        nx, ny = ((d+side-1)//side for d in (w, h))
        body = start+nx*ny*entry.size
        limit = start+v[7]
        owner = not dx and not dy
        if owner:
            base.require(base.digest(source[start:limit]) == v[8], 'Empreinte Z3 invalide')
        pointers = (ct.c_void_p * (nx*ny))()
        storage.append(pointers)
        views.append(Tile(lat, lon, w, h, pointers))
        cursor = 0
        span = math.ceil(MARGIN*w/index[key][0][3])
        for j in blocks(h, -dy, side):
            for i in blocks(w, dx, side, span):
                k = j*nx+i
                offset, a, b, crc = entry.unpack_from(source, start+k*entry.size)
                base.require(a >= 2 and b and body+offset+a+b <= limit and
                             (not owner or cursor == offset), 'Intervalle Z3 invalide')
                cursor = offset+a+b
                block = source[body+offset:body+cursor]
                base.require(zlib.crc32(block) == crc, 'CRC Z3 invalide')
                tag = block[0]
                z = block[1:a] if tag & 3 == 1 else zlib.decompress(block[1:a], -15)
                cover = block[a:] if tag & 4 else zlib.decompress(block[a:], -15)
                pixels = (ct.c_uint32 * (side*side))()
                storage.append(pixels)
                pointers[k] = ct.addressof(pixels)
                base.require(dll.SnakeDecode(z, len(z), cover, len(cover), tag,
                             min(side, w-i*side), min(side, h-j*side), pixels), 'Décodage Z3')
        if owner:
            base.require(body+cursor == limit, 'Fin de degré Z3')
    output = []

    @WRITE
    def write(data, size):
        output.append(ct.string_at(data, size))
        return 1

    header = index[key][0]
    base.require(dll.SnakeBake((Tile*len(views))(*views), len(views), header[8], write)
                 and len(output) == 1, 'Tracé Snake impossible')
    data = output[0]
    return base.HEADER.pack(MAGIC, *header[1:7], len(data), base.digest(data)), data


def build(reader, partial, progress):
    import world50_spatial as base
    dll = native(partial.parents[3])
    index, end = directory(base, reader, progress)
    # A change anywhere in Z3 also invalidates nearby cross-border profiles.
    stamp = hashlib.sha256()
    for v, _ in index.values():
        stamp.update(base.HEADER.pack(*v))
    token = partial.with_name('source.sha256')
    if not token.exists() or token.read_text('ascii') != stamp.hexdigest():
        partial.write_bytes(b'')
        base.publish(token, stamp.hexdigest())
    count = len(index)
    with partial.open('r+b') as out:
        size = out.seek(0, 2)
        out.seek(0)
        done = 0
        for v, start in index.values():
            at = out.tell()
            if at+base.HEADER.size > size:
                break
            raw = base.HEADER.unpack(out.read(base.HEADER.size))
            if (raw[0] != MAGIC or raw[1:7] != v[1:7] or
                    raw[7] < 16 or out.tell()+raw[7] > size):
                out.seek(at)
                break
            data = out.read(raw[7])
            if base.digest(data) != raw[8] or int.from_bytes(data[:8], 'little') != v[8]:
                out.seek(at)
                break
            done += 1
            progress('RESUME', done, count, start+v[7], end)
        out.truncate()
        pending = collections.deque()
        workers = os.cpu_count() or 1
        todo = iter(list(index)[done:])
        with mmap.mmap(reader.fileno(), 0, access=mmap.ACCESS_READ) as source, \
                concurrent.futures.ThreadPoolExecutor(max_workers=workers) as pool:
            while done < count:
                while len(pending) < workers and done+len(pending) < count:
                    key = next(todo)
                    v, start = index[key]
                    pending.append((start+v[7], pool.submit(bake, base, dll, source, index, key)))
                offset, task = pending.popleft()
                head, payload = task.result()
                out.write(head)
                out.write(payload)
                out.flush()
                done += 1
                progress('PACK', done, count, offset, end)
        out.write(base.END.pack(b'W50READY', count, out.tell()))
        out.flush()
        os.fsync(out.fileno())


if __name__ == '__main__':
    native(Path(sys.argv[2]), Path(sys.argv[1]))
