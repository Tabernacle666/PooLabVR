"""Read the native 128-pixel grid without resampling. Preserve the Z3 cover byte streams."""
from functools import lru_cache
import numpy as np
import zlib
import world50_spatial as base

@lru_cache(None)
def levels(w,h):
    y,x=np.indices((h,w))
    masks=[]
    seed=(x==w-1)|(y==h-1)|(((x|y)&7)==0)
    for k in (4,2,1):
        mask=(x<w-1)&(y<h-1)&(((x|y)&(k-1))==0)&(((x|y)&k)!=0)
        i,j=x[mask],y[mask]
        l=i-i%(2*k);t=j-j%(2*k)
        r=np.minimum(l+2*k,w-1);b=np.minimum(t+2*k,h-1)
        masks.append((mask,l,t,r,b,r-i,i-l,b-j,j-t,(r-l)*(b-t)))
    return seed,masks

def decode(v,mode,w,h):
    n=w*h
    bits=mode>>3
    base.require(bits<=16,'Largeur Z3 invalide')
    if (mode&3)<2:
        base.require(len(v)==1+(bits*n+7)//8 and v[0]==bits,'Plan Z3 invalide')
        q=np.unpackbits(np.frombuffer(v,'u1',offset=1),count=n*bits).reshape(bits,n)
        u=(1<<np.arange(bits,dtype=np.int32))@q
    else:
        base.require(len(v)==2*n,'Résidus Z3 incomplets')
        if (mode&3)==2:
            d=np.frombuffer(v,'<i2')
        else:
            q=np.frombuffer(v,'u1').astype(np.int32)
            u=q[:n]+256*q[n:]
    if (mode&3)!=2:
        d=(u>>1)^-(u&1)
    seed,masks=levels(w,h)
    z=np.empty((h,w),dtype=np.int16)
    offset=seed.sum()
    z[seed]=np.cumsum(d[:offset])
    for mask,l,t,r,b,x0,x1,y0,y1,den in masks:
        a=(z[t,l]*x0+z[t,r]*x1)*y0+(z[b,l]*x0+z[b,r]*x1)*y1
        z[mask]=(a+den//2)//den+d[offset:offset+len(den)]
        offset+=len(den)
    base.require(offset==n,'Nombre de résidus Z3 invalide')
    return z

def unpack(header,data):
    w,h=header[3:5]
    z=np.empty((h,w),dtype=np.int16)
    pages=((w+127)//128)*((h+127)//128)
    start=pages*base.ENTRY.size
    index=bytearray(start)
    cover=bytearray()
    cursor=0
    for i in range(pages):
        x=i%((w+127)//128)*128;y=i//((w+127)//128)*128
        dx,dy=min(128,w-x),min(128,h-y)
        off,a,b,crc=base.ENTRY.unpack_from(data,i*base.ENTRY.size)
        raw=data[start+off:start+off+a+b]
        base.require(off==cursor and a>=2 and b and len(raw)==a+b and zlib.crc32(raw)==crc,'CRC Z3 invalide')
        tag=raw[0]
        v=raw[1:a] if tag&3==1 else zlib.decompress(raw[1:a],-15)
        z[y:y+dy,x:x+dx]=decode(v,tag,dx,dy)
        labels=raw[a:]
        base.require(b==1 if tag&4 else len(zlib.decompress(labels,-15))==dx*dy,'Sol Z3 invalide')
        # Literal zero-width height plane for the existing nvCOMP cover decoder.
        page=bytes([0])+labels
        base.ENTRY.pack_into(index,i*base.ENTRY.size,len(cover),1|(tag&4),b,zlib.crc32(page))
        cover.extend(page)
        cursor+=a+b
    base.require(cursor+start==len(data),'Fin de tuile Z3 invalide')
    return z,index+cover
