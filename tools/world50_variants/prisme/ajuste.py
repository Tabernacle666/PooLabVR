from essai import *
from functools import lru_cache
@lru_cache(maxsize=1296)
def tile(t,k):
 y,x=np.mgrid[-80:81,-80:81]
 f=segment(t,k,x,y)
 a,b=np.nonzero(f)
 return a.min()-80,b.min()-80,np.ascontiguousarray(f[a.min():a.max()+1,b.min():b.max()+1])
def clipped(t,k,pos,r):
 y,x=divmod(pos,N)
 dy,dx,f=tile(t,k)
 y+=dy;x+=dx
 z=r[max(y,0):y+f.shape[0],max(x,0):x+f.shape[1]]
 part=f[max(-y,0):max(-y,0)+z.shape[0],max(-x,0):max(-x,0)+z.shape[1]]
 return z,part
def basis_cached(w):
 t=kind(w)
 if t<4:return basis(w)
 base,Q,steps=(B,104,5) if t==4 else (D,80,4)
 j,q=divmod(w-base,Q)
 k,p=divmod(j,G)
 amplitude=(-1 if q>=Q//2 else 1)*2**(1+(q%(Q//2))/steps)
 f=np.zeros((N,N))
 z,part=clipped(t,k,p,f)
 z[:]=part
 return f,amplitude
def loc(t,k,pos,r):
 z,part=clipped(t,k,pos,r)
 m=np.einsum('ij,ij',z,part);h=np.einsum('ij,ij',part,part)
 w=quant(t,k,pos,m/h)
 Q,st=(104,5) if t==4 else (80,4)
 q=(w-(B if t==4 else D))%Q
 a=(-1 if q>=Q//2 else 1)*2**(1+(q%(Q//2))/st)
 return (2*m-a*h)*a,w
def improve(w,r,old=None):
 t=kind(w)
 if not t:return w
 if t==1:
  f,a=old if old is not None else basis(w)
  return (w&~65535)+int.from_bytes(struct.pack('<e',np.sum(f*r)/N),'little')
 f,a=old if old is not None else basis(w)
 best=np.sum(f*a*(2*r-f*a)),w
 if t==2:
  j=(w-O)//8192;d=np.searchsorted(offset,j,side='right')-1
  idx=indexes[d];x,y=divmod(int(j-offset[d]),len(idx));m=kernels[d]
  for i in range(max(0,x-1),min(len(idx),x+2)):
   for j in range(max(0,y-1),min(len(idx),y+2)):
    a=m[i]@r@m[j]
    q=min(4095,round(4095*np.sqrt(abs(a)/262144)))
    A=(-1 if a<0 else 1)*262144*(q/4095)**2
    word=O+(int(offset[d])+i*len(idx)+j)*8192+int(a<0)*4096+q
    best=max(best,((2*a-A)*A,word))
 else:
  base,Q=(B,104) if t==4 else (D,80)
  k,p=divmod((w-base)//Q,G);y,x=divmod(p,N)
  for i in range(max(0,y-1),min(N,y+2)):
   for j in range(max(0,x-1),min(N,x+2)):
    best=max(best,loc(t,k,i*N+j,r))
  for a in [-1,1]:
   if 0<=k%16+a<16:best=max(best,loc(t,k+a,p,r))
  l=144 if t==4 else 192
  for k2 in range(k//l*l+k%16,(k//l+1)*l,16):best=max(best,loc(t,k2,p,r))
  for k2 in [k-l,k+l]:
   if 0<=k2<(720 if t==4 else 576):best=max(best,loc(t,k2,p,r))
 return best[1]
def decode_cached(buf):
 z=np.full((N,N),struct.unpack_from('<f',buf)[0])
 for w, in struct.iter_unpack('<I',buf[4:]):
  f,a=basis_cached(w)
  z+=f*a
 return z
def refine(z,buf,cached=False):
 # Keep the original path for the independent byte-level startup check.
 get=basis_cached if cached else basis
 reconstruct=decode_cached if cached else decode
 r=z-reconstruct(buf);arr=list(struct.unpack('<80I',buf[4:]))
 for h in range(5):
  edits=0
  for i in (range(80) if h%2==0 else reversed(range(80))):
   w=arr[i]
   f,a=get(w)
   rem=r+f*a
   v=improve(w,rem,(f,a))
   if v==w:continue
   g,c=get(v);rn=rem-g*c
   if np.sum(rn*rn)<np.sum(r*r):
    r=rn;arr[i]=v;edits+=1
  if not edits:break
 b=buf[:4]+struct.pack('<80I',*arr)
 assert abs(z-r-reconstruct(b)).max()<1e-7
 return b
