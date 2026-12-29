"""Courbes324. Keep the laboratory's candidate order, rounding, scoring and coordinate descent."""
import struct
import numpy as np
from scipy.fft import rfft2,irfft2
import essai as lab
from ajuste import refine
from cuda324 import GPU

def select(r,tag,tr,upper):
    # The laboratory keeps one winner per group of 16 orientations.
    # A GPU float never enters a word. Replay every competitive group with SciPy.
    freq,norm=lab.banks[tag]
    best=(0,lab.E)
    for i in range(0,len(freq),16):
        if upper[i//16]**2 <= best[0]:
            continue
        b=irfft2(freq[i:i+16]*tr)[:,:lab.N,:lab.N]*norm[i:i+16]
        j=int(np.argmax(abs(b)))
        s=b.flat[j]
        if not abs(s)<=upper[i//16]:
            raise ArithmeticError("Courbes324 : incohérence du calcul CUDA, bloc non publié")
        if float(s)**2>best[0]:
            h,p=divmod(j,lab.G)
            k=i+h
            w=lab.quant(tag,k,p,s*norm[k].flat[p])
            best=max(best,lab.score(r,w))
    return best

def encode(z,device,tick):
    b=struct.pack('<f',z.mean())
    r=z-struct.unpack('<f',b)[0]
    for step in range(80):
        tick()
        if device is None:
            gain,w=max(lab.choose(r,t) for t in (1,2,4,8))
        else:
            tr=rfft2(r.astype('f'),s=(lab.S,lab.S))
            bounds,cpu=device.bounds(tr,lambda:max(lab.choose(r,1),lab.choose(r,2)))
            gain,w=max(cpu,
                       select(r,4,tr,bounds[4]),select(r,8,tr,bounds[8]))
        if gain<=0:
            b+=struct.pack('<I',lab.E)*(80-step)
            break
        f,c=lab.basis(w)
        r-=f*c
        b+=struct.pack('<I',w)
    return refine(z,b)

class Encoder:
    def __init__(self,ptx):
        self.ptx=ptx
        self.device=None
        self.checked=False
    def fit(self,a,tick):
        z=np.pad(a.astype(float),((0,144-len(a)),(0,144-a.shape[1])),mode='edge')
        if z.min()==z.max():
            return struct.pack('<f',z[0,0])+struct.pack('<I',lab.E)*80
        if self.device is None:
            lab.banks={t:lab.prep(t) for t in (4,8)}
            self.device=GPU(self.ptx,lab.banks)
        buf=encode(z,self.device,tick)
        if not self.checked:
            if buf!=encode(z,None,tick):
                raise ArithmeticError('Courbes324 : divergence CUDA / laboratoire. Publication interrompue.')
            self.checked=True
        if len(buf)!=324 or not np.isfinite(lab.decode(buf)).all():
            raise ArithmeticError('Flux Courbes324 invalide')
        return buf
    def close(self):
        if self.device is not None:
            self.device.close()
