"""Lean H1. Replay the extracted vector survey offline, no GIS runtime in game."""
import array
import io
import lzma
import math
from pathlib import Path
import struct
import sys

HEADER = struct.Struct('<8sddffIII')
VERTEX = struct.Struct('<5f')


def predict(distance, height, slope, pitch):
    # Keep the measured strip. Continue its spatially averaged gradient.
    # The reference height is never an input.
    if distance <= pitch:
        return height
    return height + slope*distance


def mesh(source, progress):
    if sys.byteorder != 'little':
        raise ValueError('Little-endian survey required')
    with lzma.open(source) as f:
        tag, lat, lon, pitch, extent, n, m, wet = HEADER.unpack(f.read(HEADER.size))
        if tag != b'REACH01\0' or not (0 < wet < m and n and extent > pitch > 0):
            raise ValueError('Invalid H1 reach')
        fields = []
        for kind, length in [('f', n)]*6+[('I', m)]*3:
            data = array.array(kind)
            data.frombytes(f.read(4*length))
            if len(data) != length:
                raise ValueError('Short H1 survey')
            fields.append(data)
        if f.read(1):
            raise ValueError('Trailing H1 survey bytes')
    out = io.BytesIO()
    out.write(HEADER.pack(b'HYDRO001',lat,lon,pitch,extent,n,m,wet))
    for i,(x,y,d,z,g,control) in enumerate(zip(*fields[:6])):
        if i % 4096 == 0:
            progress('PACK',i,n+m,i,n+m)
        h = predict(d,z,g,pitch)
        if not all(map(math.isfinite,(x,y,d,h,control))):
            raise ValueError('Non-finite H1 elevation')
        out.write(VERTEX.pack(x,y,d,h,control))
    for i,face in enumerate(zip(*fields[6:])):
        if i % 4096 == 0:
            progress('PACK',n+i,n+m,n+i,n+m)
        if max(face)>=n or len(set(face))!=3:
            raise ValueError('Invalid H1 triangle')
        out.write(struct.pack('<3I',*face))
    progress('PACK',n+m,n+m,n+m,n+m)
    out.seek(0)
    return out


def build(reader, partial, progress):
    import world50_spatial as base
    import world50_dictionary as wd
    geometry = mesh(Path(__file__).with_name('reach.xz'), progress)
    count,end = base.footer(reader)
    with partial.open('w+b') as out:
        writer = wd.GlobalWriter(out,b'OASW50H1',geometry,global_placements=True)
        for i in range(count):
            raw = base.HEADER.unpack(reader.read(base.HEADER.size))
            base.require(raw[0]==base.Z3,'Référence Z3 absente')
            reader.seek(raw[7],1)
            writer.tile(raw)
            progress('PACK',i+1,count,reader.tell(),end)
        base.require(reader.tell()==end,'Référence incomplète')
        writer.finish()
