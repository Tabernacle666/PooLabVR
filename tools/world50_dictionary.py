"""World50 dictionary envelope, common to all global codecs. No data-dependent limits."""
import struct
import zlib
import world50_spatial as base

MAGIC=b'W50DICT1'
PREFIX=struct.Struct('<8s8sQII')
DIRECTORY=struct.Struct('<I')
CHUNK=1<<20  # I/O granularity only

def read_dictionary(stream,limit,on_bytes=None):
    stream.seek(0)
    raw=stream.read(PREFIX.size)
    base.require(len(raw)==PREFIX.size,'En-tête du dictionnaire incomplet')
    tag,codec,length,mode,expected=PREFIX.unpack(raw)
    base.require(tag==MAGIC and mode in (0,1) and 0<length<=limit-PREFIX.size,
                 'Format ou taille du dictionnaire invalide')
    crc=done=0
    while done<length:
        part=stream.read(min(CHUNK,length-done))
        base.require(part,'Dictionnaire tronqué')
        crc=zlib.crc32(part,crc)
        done+=len(part)
        if on_bytes:on_bytes(done,length)
    base.require(zlib.crc32(raw[:-4],crc)==expected,'CRC du dictionnaire invalide')
    return codec,bool(mode)

def check_tile(header,payload,global_placements):
    if global_placements:
        base.require(not payload,'Placements globaux avec un index local')
        return
    nx,ny=((d+base.SIDE-1)//base.SIDE for d in header[3:5])
    start=nx*ny*base.ENTRY.size
    base.require(start<=len(payload),'Index de blocs tronqué')
    data=memoryview(payload)[start:]
    for offset,a,b,crc in base.ENTRY.iter_unpack(memoryview(payload)[:start]):
        base.require(a and offset+a+b<=len(data) and
                     zlib.crc32(data[offset:offset+a+b])==crc,'Référence locale ou CRC de bloc invalide')

class GlobalWriter:
    """Write to an empty seekable file. The dictionary may be a byte buffer or a stream."""
    def __init__(self,out,codec,dictionary,*,global_placements=False,on_bytes=None):
        if isinstance(codec,str):codec=codec.encode('ascii')
        base.require(len(codec)==8 and codec.startswith(b'OASW50') and
                     all(c in b'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789' for c in codec[6:]) and
                     codec not in (b'OASW50Z2',base.Z3,base.SPATIAL),'Signature de décodeur global invalide')
        base.require('a' not in getattr(out,'mode',''),'Ouvrir le fichier en w+b, sans mode ajout')
        base.require(out.seek(0,2)==0,'Utiliser GlobalWriter.resume pour une sortie partielle')
        self.out,self.codec,self.global_placements=out,codec,bool(global_placements)
        self.count=self.directory_crc=0
        self.finished=False
        out.write(bytes(PREFIX.size))
        crc=length=0
        if hasattr(dictionary,'read'):
            chunks=iter(lambda:dictionary.read(CHUNK),b'')
        else:
            buf=memoryview(dictionary).cast('B')
            chunks=(buf[i:i+CHUNK] for i in range(0,len(buf),CHUNK))
        for part in chunks:
            out.write(part)
            crc=zlib.crc32(part,crc)
            length+=len(part)
            if on_bytes:on_bytes(length)
        base.require(length,'Le dictionnaire est vide')
        raw=PREFIX.pack(MAGIC,codec,length,int(self.global_placements),0)[:-4]
        out.seek(0)
        out.write(raw+struct.pack('<I',zlib.crc32(raw,crc)))
        out.seek(0,2)

    @classmethod
    def resume(cls,out,on_bytes=None):
        """Open a private r+b partial with a complete dictionary. Keep every whole tile."""
        self=cls.__new__(cls)
        end=out.seek(0,2)
        self.codec,self.global_placements=read_dictionary(out,end,on_bytes)
        self.out=out
        self.finished=False
        self.count=self.directory_crc=0
        while out.tell()<end:
            at=out.tell()
            if end-at<base.HEADER.size:break
            raw=out.read(base.HEADER.size)
            header=base.HEADER.unpack(raw)
            base.require(header[0]==self.codec,'Signature de tuile différente à la reprise')
            out.seek(at)
            if header[7]>end-at-base.HEADER.size:break
            header,payload=base.read_tile(out,self.codec,end)
            check_tile(header,payload,self.global_placements)
            self.directory_crc=zlib.crc32(raw,self.directory_crc)
            self.count+=1
        # The only discarded bytes are a torn last record or the footer to be regenerated.
        out.truncate()
        return self

    def tile(self,source_header,payload=b'',*,peak=None):
        base.require(not self.finished,'Archive déjà terminée')
        check_tile(source_header,payload,self.global_placements)
        lat,lon,w,h,original_peak,side=source_header[1:7]
        raw=base.HEADER.pack(self.codec,lat,lon,w,h,original_peak if peak is None else peak,
                             side,len(payload),base.digest(payload))
        self.out.write(raw)
        self.out.write(payload)
        self.directory_crc=zlib.crc32(raw,self.directory_crc)
        self.count+=1

    def finish(self):
        base.require(self.count and not self.finished,'Catalogue vide ou déjà terminé')
        self.out.write(DIRECTORY.pack(self.directory_crc))
        self.out.write(base.END.pack(b'W50READY',self.count,self.out.tell()))
        self.out.flush()
        self.finished=True
