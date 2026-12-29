"""32-bit synthesis instructions. Each stream begins with one float32 offset."""
import numpy as np, struct
from scipy.fft import dctn,idctn
N=144
# scale bins in units of grid intervals
sigmas=[.5,1,2,4,8,16,32,64]
p=np.arange(N,dtype=float)
kernels=[];indexes=[]
for s in sigmas:
 idx=np.unique(np.r_[np.arange(0,N,max(1,int(s))),N-1]);indexes.append(idx)
 a=np.exp(-.5*((p[None,:]-idx[:,None])/s)**2)
 a/=np.linalg.norm(a,axis=1)[:,None];kernels.append(a)
C=idctn(np.eye(N),axes=[1],norm='ortho')
def atom(tag,r,c,d):
 if tag==0:return C[r],C[c]
 s=sigmas[d]
 def g(j):
  v=np.exp(-.5*((p-j)/s)**2)
  return v/np.linalg.norm(v)
 return g(r),g(c)
def encode(tag,r,c,d,coef):
 if tag==0:val=struct.unpack('<H',struct.pack('<e',coef/N))[0]
 else:
  # normalized amplitude, quadratic 12 magnitude bits and 1 sign
  v=min(4095,round(4095*np.sqrt(abs(coef)/262144)))
  val=(d<<13)|((coef<0)<<12)|v
 return struct.pack('<I',int((int(tag)<<31)|((int(r)*N+int(c))<<16)|int(val)))
def unpack(w):
 tag=w>>31;r,c=divmod((w>>16)&32767,N);d=(w>>13)&7
 if tag==0:val=struct.unpack('<e',struct.pack('<H',w&65535))[0]*N
 else:val=(-1 if w&4096 else 1)*262144*((w&4095)/4095)**2
 return tag,r,c,d,val
