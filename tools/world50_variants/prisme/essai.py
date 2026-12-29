import os
os.environ['OPENBLAS_NUM_THREADS']='1'
import numpy as np,struct
from scipy.fft import rfft2,irfft2,dctn
from atoms import N,atom,unpack,encode,kernels,indexes
G=N*N
O=G*65536
offset=np.cumsum([0]+[len(idx)**2 for idx in indexes])
B=O+int(offset[-1])*8192
D=B+720*G*104
E=D+576*G*80
assert E<2**32
S=224
sections=[(2,2,0),(3,3,1.5),(5,5,3),(8,8,0),(19,19,0),(2,9,0),(9,2,0),(3,20,0),(20,3,0)]
def params(t,k):
 i,r=divmod(k,16)
 if t==4:return 4*2**(i//9),sections[i%9],np.pi*r/16,0
 return 16*2**(i//12),sections[[0,1,2,3,5,6][i//2%6]],np.pi*r/16,1 if i%2 else -1
def segment(t,k,x,y):
 length,(left,right,cap),theta,sign=params(t,k)
 u=x*np.cos(theta)+y*np.sin(theta)
 v=y*np.cos(theta)-x*np.sin(theta)
 if sign:
  slope=sign*2*u/length
  v=(v-slope*u/2)/np.sqrt(1+slope*slope)
 cross=np.clip((np.where(v<0,left,right)-np.abs(v))/(np.where(v<0,left,right)-cap),0,1)
 f=np.clip((.8*length-np.abs(u))/(.65*length),0,1)
 return cross**2*(1+(2 if cap else 1.5)*(1-cross))*f*f*(3-2*f)
def kind(w):return 1 if w<O else 2 if w<B else 4 if w<D else 8 if w<E else 0
def recode(w):
 if w>>31==0:return w
 _,r,c,d,a=unpack(w);idx=indexes[d]
 return O+(int(offset[d])+int(np.searchsorted(idx,r))*len(idx)+int(np.searchsorted(idx,c)))*8192+(w&8191)
def basis(w):
 t=kind(w)
 if t==0:return np.zeros((N,N)),0
 if t==1:
  _,r,c,d,a=unpack(w);return np.outer(*atom(0,r,c,d)),a
 if t==2:
  j,q=divmod(w-O,8192);d=np.searchsorted(offset,j,side='right')-1
  y,x=divmod(int(j-offset[d]),len(indexes[d]));m=kernels[d]
  return np.outer(m[y],m[x]),((-1 if q&4096 else 1)*262144*((q&4095)/4095)**2)
 start,Q,steps=(B,104,5) if t==4 else (D,80,4)
 j,q=divmod(w-start,Q);k,p=divmod(j,G);y,x=divmod(p,N)
 a=(-1 if q>=Q//2 else 1)*2**(1+(q%(Q//2))/steps)
 return segment(t,k,np.arange(N)[None,:]-x,np.arange(N)[:,None]-y),a
def decode(buf):
 assert len(buf)==324
 z=np.full((N,N),struct.unpack_from('<f',buf)[0])
 for w, in struct.iter_unpack('<I',buf[4:]):
  f,a=basis(w);z+=f*a
 return z
def quant(t,k,pos,a):
 start,Q,steps=(B,104,5) if t==4 else (D,80,4)
 q=int(np.clip(round(steps*(np.log2(max(2,abs(a)))-1)),0,Q//2-1))+(Q//2 if a<0 else 0)
 return start+(int(k)*G+int(pos))*Q+q
def gauss(r):
 best=-1
 for d,(idx,F) in enumerate(zip(indexes,kernels)):
  t=F@r@F.T
  j=np.argmax(abs(t));y,x=divmod(int(j),len(idx))
  if abs(t[y,x])>best:
   best=abs(t[y,x]);par=1,idx[y],idx[x],d,t[y,x]
 return recode(int.from_bytes(encode(*par),'little'))
def wave(r):
 t=dctn(r,norm='ortho');j=np.argmax(abs(t));y,x=divmod(int(j),N)
 return int.from_bytes(encode(0,y,x,0,t[y,x]),'little')
def prep(t):
 # Independent FFTs. Each worker writes its own slots in the original order.
 from concurrent.futures import ThreadPoolExecutor
 cores=getattr(os,'process_cpu_count',os.cpu_count)() or 1
 m=np.arange(S);m=np.where(m<S//2,m,m-S);u=m[None,:];v=m[:,None]
 count=720 if t==4 else 576
 freq=np.empty((count,S,S//2+1),'c8')
 norm=np.empty((count,N,N),'f')
 a0=rfft2(np.ones((N,N),'f'),s=(S,S))
 def fill(start,end):
  for k in range(start,end):
   a=segment(t,k,u,v).astype('f')
   assert not np.any(a[(abs(u)>S-N)|(abs(v)>S-N)])
   freq[k]=rfft2(a).conj()
   norm[k]=1/np.sqrt(irfft2(a0*rfft2(a*a).conj())[:N,:N])
 width=(count+cores-1)//cores
 with ThreadPoolExecutor(max_workers=cores) as workers:
  futures=[workers.submit(fill,i,min(i+width,count)) for i in range(0,count,width)]
  for f in futures:f.result()
 return freq,norm
def score(r,w):
 f,a=basis(w);return np.sum(f*a*(2*r-f*a)),w
def choose(r,t):
 if t==1:return score(r,wave(r))
 if t==2:return score(r,gauss(r))
 best=(0,E)
 freq,norm=banks[t];tr=rfft2(r.astype('f'),s=(S,S))
 for i in range(0,len(freq),16):
  b=irfft2(freq[i:i+16]*tr)[:,:N,:N]*norm[i:i+16]
  j=np.argmax(abs(b));h,p=divmod(int(j),G);s=b.flat[j]
  if float(s)**2>best[0]:
   k=i+h;v=quant(t,k,p,s*norm[k].flat[p])
   best=max(best,score(r,v))
 return best
