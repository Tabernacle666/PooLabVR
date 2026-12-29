"""Full OBDC search. GPU maxima have no authority to write an instruction."""
import struct
from concurrent.futures import ThreadPoolExecutor
from functools import lru_cache
import numpy as np
from scipy.fft import rfft2,irfft2
import essai as lab
from ajuste import refine,basis_cached,decode_cached
from cuda324 import GPU,spectral_norm

def norm_ratios(tag,norm):
    # The lab's normalizers are computed by float FFT. Bound their discrepancy
    # from the true clipped double kernels used to score the quantized word.
    # Integral of f^2 over the 144x144 footprint at *every* possible centre.
    axis=np.arange(1-lab.N,lab.N)
    pos=lab.N-1-np.arange(lab.N)
    idx=np.ix_(pos,pos)
    ratios=[]
    for k,n in enumerate(norm):
        f=lab.segment(tag,k,axis[None,:],axis[:,None])
        sat=np.pad((f*f).cumsum(0).cumsum(1),((1,0),(1,0)))
        y,x=idx
        area=sat[y+lab.N,x+lab.N]-sat[y,x+lab.N]-sat[y+lab.N,x]+sat[y,x]
        # Include roundoff of both cumulative sums, four corners and the score.
        guard=np.finfo(float).eps*(4*len(axis)+4)*sat[-1,-1]
        low=(np.sqrt(area-guard)*n).min()
        if not low>0:raise ArithmeticError('Normalisation Courbes324 invalide')
        ratios.append(max(1.,1./low))
    return np.asarray(ratios)

@lru_cache(None)
def ratios():
    return np.concatenate([norm_ratios(t,lab.banks[t][1]) for t in (4,8)])

def select(r,tr,peaks,margin,linear):
    # A cohort is the laboratory's original set of 16 orientations. A profile
    # is replayed if its interval can contain the largest response in its cohort.
    hi=(peaks+margin).reshape(-1,16)
    lo=(peaks-margin).reshape(-1,16).max(axis=1)
    maxima=peaks.reshape(-1,16).max(axis=1)
    if not np.all(lo<=hi.max(axis=1)):raise ArithmeticError('Bornes CUDA invalides')
    # Gain after quantization <= exact normalized correlation squared.
    upper=(hi*ratios().reshape(-1,16)).max(axis=1)**2
    split=len(lab.banks[4][0])//16
    cache={}
    def replay(group):
        group=int(group)
        if group in cache:return cache[group]
        tag,start=(4,16*group) if group<split else (8,16*(group-split))
        freq,norm=lab.banks[tag]
        profiles=np.flatnonzero(hi[group]>=lo[group])+start
        b=irfft2(freq[profiles]*tr)[:,:lab.N,:lab.N]*norm[profiles]
        j=int(np.argmax(abs(b)))
        h,p=divmod(j,lab.G)
        k=int(profiles[h])
        s=b.flat[j]
        if not lo[group]<=abs(float(s))<=hi[group,k-start]:
            raise ArithmeticError('Réponse CUDA hors des bornes du laboratoire')
        w=lab.quant(tag,k,p,s*norm[k].flat[p])
        f,a=basis_cached(w)
        score=np.sum(f*a*(2*r-f*a)),w
        if not score[0]<=upper[group]:raise ArithmeticError('Gain CUDA incohérent')
        cache[group]=float(s)**2,score
        return cache[group]
    # Establish a guaranteed floor. Either the strongest cohort passes the
    # original gate, or the incumbent already beats its squared response.
    floor=max(0.,linear[0])
    top=int(np.argmax(maxima))
    if upper[top]>=floor:
        gate,candidate=replay(top)
        floor=max(floor,min(gate,candidate[0]))
    best=[(0,lab.E),(0,lab.E)]
    for group in np.flatnonzero(upper>=floor):
        family=int(group>=split)
        if upper[group]<best[family][0]:continue
        gate,candidate=replay(group)
        if gate<=floor and candidate[0]>=floor:
            # Borderline normalization or ties: reconstruct preceding gates
            # exactly, including cohorts originally below the global floor.
            best[family]=(0,lab.E)
            for prev in range(split if family else 0,group):
                if upper[prev]<best[family][0]:continue
                g,v=replay(prev)
                if g>best[family][0]:best[family]=max(best[family],v)
        if gate>best[family][0]:
            best[family]=max(best[family],candidate)
    return max(linear,*best)

class Pursuit:
    def __init__(self,z):
        self.z=z
        self.buf=bytearray(struct.pack('<f',z.mean()))
        self.r=z-struct.unpack('<f',self.buf)[0]
        self.prepare()
    def prepare(self):
        self.tr=rfft2(self.r.astype('f'),s=(lab.S,lab.S))
    def advance(self,peaks,scale):
        r=self.r
        linear=max(lab.choose(r,1),lab.choose(r,2))
        gain,w=select(r,self.tr,peaks,scale*spectral_norm(self.tr),linear)
        if gain<=0:
            self.buf.extend(struct.pack('<I',lab.E)*((324-len(self.buf))//4))
        else:
            f,c=basis_cached(w)
            r-=f*c
            self.buf.extend(struct.pack('<I',w))
        if len(self.buf)<324:self.prepare()

def reference(z,tick):
    buf=struct.pack('<f',z.mean())
    r=z-struct.unpack('<f',buf)[0]
    for step in range(80):
        tick()
        gain,w=max(lab.choose(r,t) for t in (1,2,4,8))
        if gain<=0:
            buf+=struct.pack('<I',lab.E)*(80-step)
            break
        f,c=lab.basis(w)
        r-=f*c
        buf+=struct.pack('<I',w)
    return refine(z,buf)

def complete(state):
    buf=refine(state.z,bytes(state.buf),cached=True)
    if len(buf)!=324 or not np.isfinite(decode_cached(buf)).all():
        raise ArithmeticError('Flux Courbes324 invalide')
    return buf

class Encoder:
    def __init__(self,ptx):
        self.ptx=ptx
        self.device=None
        self.checked=False
        # A single ordered refinement lane overlaps the next GPU search.
        self.pool=ThreadPoolExecutor(max_workers=1)
    def open(self):
        lab.banks={t:lab.prep(t) for t in (4,8)}
        ratios.cache_clear()
        ratios()
        self.device=GPU(self.ptx,lab.banks)
        self.scale=np.concatenate([self.device.envelope[t] for t in (4,8)])
    def fit(self,a,tick):
        return next(self.many([a],tick))
    def many(self,blocks,tick):
        # Double-buffer independent residuals. While the GPU works on the
        # next grid, the host settles the previous one in laboratory order.
        ready={}
        active=[]
        sent=0
        def flush():
            nonlocal sent
            while sent in ready:
                item=ready.pop(sent)
                sent+=1
                yield item if isinstance(item,bytes) else item.result()
        def solve():
            current=active.pop(0)
            self.device.submit(current[1].tr)
            while True:
                tick()
                peaks=self.device.receive()
                following=active.pop(0) if active else None
                if following:self.device.submit(following[1].tr)
                i,state=current
                state.advance(peaks,self.scale)
                if len(state.buf)==324:
                    if not self.checked:
                        buf=complete(state)
                        if buf!=reference(state.z,tick):
                            raise ArithmeticError('Divergence CUDA / laboratoire. Publication interrompue.')
                        self.checked=True
                        ready[i]=buf
                    else:
                        ready[i]=self.pool.submit(complete,state)
                else:
                    active.append(current)
                if following is None:
                    if not active:break
                    following=active.pop(0)
                    self.device.submit(following[1].tr)
                current=following
        for i,a in enumerate(blocks):
            if a.min()==a.max():
                ready[i]=struct.pack('<f',a[0,0])+struct.pack('<I',lab.E)*80
            else:
                if self.device is None:self.open()
                z=np.pad(a.astype(float),((0,144-len(a)),(0,144-a.shape[1])),mode='edge')
                active.append((i,Pursuit(z)))
                if len(active)==2:
                    solve()
                    # Drain previous pair before allowing another pair in the queue.
                    while sent<i-1:
                        item=ready.pop(sent)
                        sent+=1
                        yield item if isinstance(item,bytes) else item.result()
            if not active and all(isinstance(v,bytes) for v in ready.values()):yield from flush()
        if active:solve()
        yield from flush()
    def close(self):
        self.pool.shutdown()
        if self.device is not None:self.device.close()
