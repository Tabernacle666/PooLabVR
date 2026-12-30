"""Run after hair17.py, in the directory with the three Take 16 files."""
import numpy as np,struct
from math import pi
rng=np.random.default_rng(1616)
f=open('Lara16.bin','rb');f.read(4)
r=open('Lara16.rig','rb');r.read(4)
aux=open('Lara17.rig','wb');aux.write(b'R17A'+r.read(9*21*12))
o=open('Lara17.bin','wb');o.write(b'L17A')
def emit(g,c,I,D,W,m=0):
 assert len(W)<65536 and I.size<=600000 and W.shape==(len(D[0]),8)
 o.write(struct.pack('<B3sBII',g,bytes.fromhex(c),m,len(W),I.size))
 o.write(I.astype('<u2').tobytes());o.write(D.tobytes())
 aux.write(struct.pack('<I',len(W)));aux.write(W.astype('u1').tobytes())
def pos(D):return D[:,:,:6].copy().view('<i2')/16000
def coords(D,X):
 assert np.abs(X).max()<2
 D[:,:,:6]=np.rint(X*16000).astype('<i2').view('u1')
while True:
 g=f.read(1)[0]
 if g==254:
  f=open('Lara16.face','rb');f.read(4);o.write(bytes([254]));o.close()
  o=open('Lara17.face','wb');o.write(b'F17A');continue
 if g==255:break
 c,m,v,n=struct.unpack('<3sBII',f.read(12));c=c.hex()
 I=np.fromfile(f,'<u2',n).reshape(-1,3)
 D=np.fromfile(f,'u1',[1,9,20,1][g%4]*v*9).reshape(-1,v,9)
 assert struct.unpack('<I',r.read(4))[0]==v
 W=np.fromfile(r,'u1',8*v).reshape(v,8)
 X=pos(D);x,y,z=X[0].T
 if g==24:g=0
 if g>=8:continue
 if g==2:
  # Blend the authored smile into the neutral face without opening the jaw wide.
  smile=D[:1].copy()
  xx=X[0]+.24*(X[13]-X[0])
  if c=='b87956':
   xx[:,1]+=.0034*np.exp(-((np.abs(x)-.021)/.011)**2-((y-1.629)/.012)**2)*np.clip((-z-.11)/.027,0,1)
  coords(smile,xx[None]);D=np.concatenate((D,smile))
 if g==0 and v in (28226,52480,13504,8928):
  lift=np.clip((y-1.655)/.13,0,1)*np.clip((z+.159)/.045,0,1)
  X[0]+=lift[:,None]*(X[0]-[0,1.68,-.047])*[.134,.103,.09]
  coords(D,X)
 emit(g,c,I,D,W,m)
def unit(a):return a/np.maximum(1.e-12,np.linalg.norm(a,axis=-1,keepdims=True))
def surface(g,c,A,W,F,metal=0):
 A=np.array(A);F=np.asarray(F);D=np.zeros((*A.shape[:2],9),'u1');coords(D,A)
 for j,V in enumerate(A):
  N=np.zeros_like(V);a,b,d=V[F].transpose(1,0,2)
  area=np.cross(b-a,d-a)
  for k in range(3):np.add.at(N,F[:,k],area)
  N=unit(N);N[np.linalg.norm(N,axis=1)<.5]=[0,0,-1]
  D[j,:,6:]=np.rint(N*127).astype('i1').view('u1')
 emit(g,c,F,D,W,metal)
def grid(rows,cols):
 a=np.arange((rows-1)*cols);b=a-a%cols+(a+1)%cols
 return np.stack([[a,b,b+cols],[a,b+cols,a+cols]],axis=-1).transpose(1,2,0).reshape(-1,3)
def binding(n,bone):return np.tile([bone,0,0,0,255,0,0,0],(n,1))
# Keep the sculpted crown beneath fine tapered fibres following the authored part.
guides=np.load('guides.npy');t=np.linspace(0,1,38)[None,:,None]
for layer in range(4):
 p=guides.copy()
 u=unit((p-[0,1.675,-.049])*[1,1,.78])
 f=np.sin(t*pi)**.64
 p+=u*f*rng.uniform(.002,.011+layer*.003,(len(p),1,1))
 p+=f*rng.normal(0,.0016,(len(p),1,3))*np.sin(6*t+rng.uniform(0,6,(len(p),1,1)))
 tangent=unit(np.gradient(p,axis=1));side=unit(np.cross(tangent,u))
 w=(.00068-.00013*layer)*(.21+.79*f)
 tri=np.stack([p+side*w,p-side*w,p+u*w*.62],axis=2)
 F=(grid(38,3)[None]+np.arange(len(p))[:,None,None]*114).reshape(-1,3)
 V=tri.reshape(-1,3)
 surface(0,['301911','372016','44271c','532e1d'][layer],[V],binding(len(V),3),F)
aux.close();o.write(bytes([255]));o.close()
from cotton17 import bake
from pathlib import Path
bake(Path('.'))
