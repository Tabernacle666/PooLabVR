"""Restore native Z3 pages on CUDA. Preserve label bytes and validate every page."""
import ctypes as ct
import os
import numpy as np
import zlib
import world50_spatial as base

class Source:
    def __init__(self,job):
        from stage import resolve
        path=resolve(job)
        with os.add_dll_directory(str(path.parent)):
            self.module=ct.CDLL(str(path))
        self.verify=self.module.PrismeVerify
        self.verify.argtypes=[ct.c_char_p,ct.c_size_t,ct.c_char_p,ct.c_uint]
        self.verify.restype=ct.c_int
        self.unpack=self.module.PrismeExpand
        self.unpack.argtypes=[ct.c_char_p,ct.c_size_t,ct.c_void_p,ct.c_uint]
        self.unpack.restype=ct.c_int
        self.restore=self.module.PrismeRestore
        self.restore.argtypes=[ct.c_uint,ct.c_uint,ct.c_char_p,ct.c_size_t,
                               ct.c_void_p,ct.c_char_p,ct.c_size_t]
        self.restore.restype=ct.c_int
    def expand(self,packed,count):
        dest=ct.create_string_buffer(324*count)
        base.require(self.unpack(packed,len(packed),dest,count),'Prisme : lecture du bloc P4 impossible')
        return dest.raw
    def __call__(self,header,data):
        w,h=header[3:5]
        cover=labels_of(header,data)
        z=np.empty((h,w),dtype='<i2')
        error=ct.create_string_buffer(1024)
        if not self.restore(w,h,data,len(data),z.ctypes.data,error,len(error)):
            raise RuntimeError(error.value.decode(errors='replace'))
        return z,cover

def labels_of(header,data):
    w,h=header[3:5]
    pages=((w+127)//128)*((h+127)//128)
    start=pages*base.ENTRY.size
    index=bytearray(start)
    cover=bytearray()
    cursor=0
    for i in range(pages):
        off,a,b,crc=base.ENTRY.unpack_from(data,i*base.ENTRY.size)
        raw=data[start+off:start+off+a+b]
        base.require(off==cursor and a>=2 and b and len(raw)==a+b and zlib.crc32(raw)==crc,'CRC Z3 invalide')
        tag=raw[0]
        labels=raw[a:]
        base.require(tag<17*8 and (not tag&4 or b==1),'Sol Z3 invalide')
        # Literal zero-width height plane for the existing nvCOMP cover decoder.
        page=bytes([0])+labels
        base.ENTRY.pack_into(index,i*base.ENTRY.size,len(cover),1|(tag&4),b,zlib.crc32(page))
        cover.extend(page)
        cursor+=a+b
    base.require(cursor+start==len(data),'Fin de tuile Z3 invalide')
    return index+cover
