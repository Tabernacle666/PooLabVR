"""Strates T1. The CPU handles the envelope, verified I/O and checkpoints only."""
import ctypes as ct
import hashlib
import os
from pathlib import Path
import struct
import zlib
import world50_dictionary as wd
import world50_spatial as base
from stage import resolve

MAGIC = b'OASW50T1'
RECORD = struct.Struct('<hhQIII')
ADDRESS = struct.Struct('<Q')
TABLE = 180 * 360 * ADDRESS.size
FIRST = wd.PREFIX.size + TABLE

def layout(w, h):
    pages = ((w+127)//128)*((h+127)//128)
    knots = (1+(w-1+127)//128)*(1+(h-1+127)//128)
    cells = ((w+31)//32)*((h+31)//32)
    header = 3 + (knots+cells+1)//2 + (cells+1)//2 + pages + 1
    return pages, header, max(header, (w*h+255)//256)

class Encoder:
    def __init__(self, job):
        library = resolve(job)
        self.scope = os.add_dll_directory(str(library.parent))
        self.dll = ct.CDLL(str(library))
        self.pack = self.dll.PackStratesT1
        self.pack.restype = ct.c_size_t
        self.pack.argtypes = [ct.c_uint, ct.c_uint, ct.c_char_p, ct.c_size_t, ct.c_void_p,
                              ct.c_size_t, ct.c_void_p, ct.c_int, ct.c_void_p, ct.c_size_t]
        self.name = ct.create_string_buffer(256)
        self.error = ct.create_string_buffer(1024)

    @property
    def device(self):
        return self.name.value.decode(errors='replace') or 'CUDA'

    def __call__(self, h, data):
        w, rows = h[3:5]
        dest = ct.create_string_buffer(layout(w, rows)[2]*4)
        size = self.pack(w, rows, data, len(data), dest, len(dest),
                         self.name, len(self.name), self.error, len(self.error))
        if not size:
            raise RuntimeError('Strates CUDA ' + self.error.value.decode(errors='replace'))
        return dest.raw[:size]

def cover(h, data):
    # Copy the native compressed labels byte-for-byte. The zero plane lets
    # the common GPU loader inflate the labels without the original heights.
    pages = layout(*h[3:5])[0]
    size = pages * base.ENTRY.size
    index, payload = bytearray(size), bytearray()
    view = memoryview(data)
    cursor = 0
    for i in range(pages):
        off, a, b, crc = base.ENTRY.unpack_from(data, i*base.ENTRY.size)
        block = view[size+off:size+off+a+b]
        base.require(off == cursor and a >= 2 and b and len(block) == a+b and
                     zlib.crc32(block) == crc, 'Bloc Z3 corrompu')
        flag = 1 | (block[0] & 4)
        base.require(flag == 1 or b == 1, 'Couverture Z3 invalide')
        start = len(payload)
        payload.append(0)
        payload.extend(block[a:])
        base.ENTRY.pack_into(index, i*base.ENTRY.size, start, flag, b,
                             zlib.crc32(memoryview(payload)[start:]))
        cursor += a+b
    base.require(cursor+size == len(data), 'Fin Z3 invalide')
    return index+payload

def validate(h, z, labels):
    pages, header, capacity = layout(*h[3:5])
    base.require(len(z) == 4 or (4*header <= len(z) <= 4*capacity),
                 'Taille du relief Strates invalide')
    if len(z) != 4:
        offsets = struct.unpack_from(f'<{pages+1}I', z, 4*(header-pages-1))
        base.require(offsets[0] == 4*header and offsets[-1] == len(z) and
                     all(0 <= b-a <= 4*128*128 for a, b in zip(offsets, offsets[1:])),
                     'Index du relief Strates invalide')
    size = pages*base.ENTRY.size
    cursor = 0
    for off, flag, b, crc in base.ENTRY.iter_unpack(memoryview(labels)[:size]):
        block = memoryview(labels)[size+off:size+off+b+1]
        base.require(off == cursor and b and (flag == 1 or (flag == 5 and b == 1)) and
                     len(block) == b+1 and block[0] == 0 and zlib.crc32(block) == crc,
                     'Couverture Strates invalide')
        cursor += b+1
    base.require(cursor+size == len(labels), 'Fin de couverture Strates invalide')

def catalogue(reader, progress):
    count, end = base.footer(reader)
    entries, seen = [], set()
    signature = hashlib.sha256()
    for i in range(count):
        pos = reader.tell()
        raw = reader.read(base.HEADER.size)
        h = base.HEADER.unpack(raw)
        base.require(h[0] == base.Z3 and h[1:3] not in seen and h[4] == base.ROWS and
                     -90 <= h[1] < 90 and -180 <= h[2] < 180 and 0 < h[3] <= h[4] and
                     h[6] == base.SIDE and reader.tell()+h[7] <= end, 'Catalogue World50 Z3 invalide')
        seen.add(h[1:3])
        entries.append((pos, h))
        signature.update(raw)
        reader.seek(h[7], 1)
        progress('RESUME', i+1, count, reader.tell(), end)
    base.require(reader.tell() == end, 'Couverture World50 incomplète')
    return entries, end, signature.hexdigest()

def record(h, z, labels):
    head = RECORD.pack(*h[1:3], h[8], len(z), len(labels), 0)[:-4]
    return head + wd.DIRECTORY.pack(zlib.crc32(labels, zlib.crc32(z, zlib.crc32(head))))

def recover(out, entries, progress):
    length = out.seek(0, 2)
    if length < FIRST:
        out.seek(0)
        out.write(bytes(FIRST))
    out.seek(FIRST)
    offsets = []
    for i, (_, h) in enumerate(entries):
        at = out.tell()
        head = out.read(RECORD.size)
        if len(head) < RECORD.size:
            out.seek(at)
            break
        lat, lon, source, n, m, _ = RECORD.unpack(head)
        if out.tell()+n+m > length:
            out.seek(at)
            break
        base.require((lat, lon, source) == (*h[1:3], h[8]) and
                     n <= 4*layout(*h[3:5])[2] and m <= h[7], 'Reprise Strates incompatible')
        z, labels = out.read(n), out.read(m)
        if head != record(h, z, labels):
            base.require(out.tell() == length, 'CRC Strates invalide avant la dernière tuile')
            out.seek(at)
            break
        validate(h, z, labels)
        offsets.append(at-wd.PREFIX.size)
        progress('RESUME', i+1, len(entries), out.tell(), length)
    out.truncate()  # only the unfinished degree or the regenerable directory
    return offsets

def finish(out, entries, offsets, progress):
    end = out.tell()
    table = bytearray(TABLE)
    for (_, h), pos in zip(entries, offsets, strict=True):
        ADDRESS.pack_into(table, ((h[1]+90)*360+h[2]+180)*8, pos)
    out.seek(wd.PREFIX.size)
    out.write(table)
    out.seek(wd.PREFIX.size)
    crc = 0
    while out.tell() < end:
        chunk = out.read(min(wd.CHUNK, end-out.tell()))
        base.require(chunk, 'Lecture Strates incomplète')
        crc = zlib.crc32(chunk, crc)
        progress('CHECK', 0, len(entries), out.tell(), end)
    head = wd.PREFIX.pack(wd.MAGIC, MAGIC, end-wd.PREFIX.size, 1, 0)[:-4]
    out.seek(0)
    out.write(head + wd.DIRECTORY.pack(zlib.crc32(head, crc)))
    out.seek(end)
    crc = 0
    for _, h in entries:
        row = base.HEADER.pack(MAGIC, *h[1:7], 0, base.digest(b''))
        out.write(row)
        crc = zlib.crc32(row, crc)
    out.write(wd.DIRECTORY.pack(crc))
    out.write(base.END.pack(b'W50READY', len(entries), out.tell()))
    out.flush()
    os.fsync(out.fileno())

def bake(reader, partial, progress, factory):
    entries, end, signature = catalogue(reader, progress)
    source = partial.with_name('strates.source')
    if partial.exists() and partial.stat().st_size:
        base.require(source.is_file() and source.read_text('ascii') == signature,
                     'Source World50 différente, reprise Strates conservée')
    else:
        base.publish(source, signature)
    count = len(entries)
    total = sum(h[3]*h[4] for _, h in entries)
    with partial.open('r+b' if partial.exists() else 'w+b') as out:
        offsets = recover(out, entries, progress)
        done = len(offsets)
        position = sum(h[3]*h[4] for _, h in entries[:done])
        if done < count:
            progress('PACK', done, count, position, total, dict(validating=True))
            encoder = factory(partial.parent)
        for i in range(done, count):
            pos, h = entries[i]
            reader.seek(pos)
            actual, data = base.read_tile(reader, base.Z3, end)
            base.require(actual == h, 'Source World50 modifiée')
            progress('PACK', i, count, position, total, dict(gpu=encoder.device))
            z = encoder(h, data)
            labels = cover(h, data)
            validate(h, z, labels)
            offsets.append(out.tell()-wd.PREFIX.size)
            out.write(record(h, z, labels))
            out.write(z)
            out.write(labels)
            out.flush()
            position += h[3]*h[4]
            progress('PACK', i+1, count, position, total, dict(gpu=encoder.device))
        finish(out, entries, offsets, progress)

def build(reader, partial, progress):
    bake(reader, partial, progress, Encoder)
