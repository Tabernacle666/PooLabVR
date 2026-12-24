"""Run beside the three Take 17 files and tips.json."""
import numpy as np,struct
from math import pi
rng=np.random.default_rng(1717)
f=open('Lara17.bin','rb');f.read(4)
r=open('Lara17.rig','rb');r.read(4)
aux=open('Lara18.rig','wb');aux.write(b'R18A'+r.read(9*21*12))
o=open('Lara18.bin','wb');o.write(b'L18A')
def emit(g,c,I,D,W,m=0):
 assert len(W)<65536 and I.size<=600000 and W.shape==(len(D[0]),8)
 o.write(struct.pack('<B3sBII',g,bytes.fromhex(c),m,len(W),I.size))
 o.write(I.astype('<u2').tobytes());o.write(D.tobytes())
 aux.write(struct.pack('<I',len(W)));aux.write(W.astype('u1').tobytes())
def pos(D):return D[:,:,:6].copy().view('<i2')/16000
def coords(D,X):
 assert np.abs(X).max()<2
 D[:,:,:6]=np.rint(X*16000).astype('<i2').view('u1')
import json
tips=json.load(open("tips.json"))
extra=[]
def subset(g,c,I,D,W):
 ids,index=np.unique(I,return_inverse=True);emit(g,c,index.reshape(-1,3),D[:,ids],W[ids])
def cut(g,I,D,W,d):
 # Clip every pose on the same rest edges, interpolate the four largest influences.
 edges={};faces=[];out=[];weights=[]
 for tri in I:
  p=[]
  for i,j in zip(tri,np.roll(tri,-1)):
   if d[i]>=0:p.append(i)
   if (d[i]>=0)==(d[j]>=0):continue
   a,b=sorted((i,j))
   if (a,b) not in edges:
    t=d[a]/(d[a]-d[b])
    edges[a,b]=len(W)+len(out)
    q=D[:,a:a+1].copy()
    coords(q,X[:,a:a+1]*(1-t)+X[:,b:b+1]*t)
    n=(1-t)*D[:,a,6:].view('i1')+t*D[:,b,6:].view('i1')
    q[:,0,6:]=np.rint(n).astype('i1').view('u1')
    out.append(q)
    w=np.zeros(256)
    for k,s in [(a,1-t),(b,t)]:np.add.at(w,W[k,:4],W[k,4:]*s)
    ids=np.argsort(-w)[:4]
    weights.append(np.r_[ids,np.rint(w[ids])])
   p.append(edges[a,b])
  for k in range(2,len(p)):faces.append([p[0],p[k-1],p[k]])
 return g,'fa2385',np.array(faces),np.concatenate([D]+out,axis=1),np.vstack([W,weights]).astype('u1')
def relief(D,X,g):
 # Normal-only detail, in the bind frame. Rotate slopes to each posed normal.
 a,h,b=X[0].T;s=np.sign(a);a=abs(a)
 slope=np.zeros_like(X[0])
 def ridge(u,w,region,amount,component):
  slope[:,component]+=amount*region*u/w*np.exp(-.5*(u/w)**2)
 if g==0:
  hand=np.exp(-((h-.966)/.052)**4)*(a>.179)
  for z0 in [-.198,-.177,-.154,-.133]:
   ridge(b-z0-(h-.91)*(-.155-z0)*7,.0026,hand,.14,2)
  ridge(b+.156+.17*(h-1)+.003*np.sin(130*h),.0017,hand,.095,2)
  ridge(a-.024-.22*(h-1.5),.005,s*np.exp(-((h-1.55)/.067)**4)*(b<-.078),.11,0)
 if g==1:
  foot=(h<.12)*(h>.038)*np.exp(-((b+.116)/.045)**4)
  for x0 in [.086,.106,.122,.139]:
   ridge(a-x0-(b+.16)*(.105-x0)*6,.0035,foot*s,.13,0)
 n=D[:,:,6:].view('i1')/127.
 slope-=n[0]*np.sum(n[0]*slope,axis=1)[:,None]
 n+=slope[None]
 D[:,:,6:]=np.rint(127*n/np.maximum(.001,np.linalg.norm(n,axis=2,keepdims=True))).astype('i1').view('u1')

while True:
 g=f.read(1)[0]
 if g==254:
  f=open('Lara17.face','rb');f.read(4);o.write(bytes([254]));o.close()
  o=open('Lara18.face','wb');o.write(b'F18A');continue
 if g==255:break
 c,m,v,n=struct.unpack('<3sBII',f.read(12));c=c.hex()
 I=np.fromfile(f,'<u2',n).reshape(-1,3)
 D=np.fromfile(f,'u1',[1,9,21,1][g%4]*v*9).reshape(-1,v,9)
 assert struct.unpack('<I',r.read(4))[0]==v
 W=np.fromfile(r,'u1',8*v).reshape(v,8)
 X=pos(D);x,y,z=X[0].T
 if g in (4,5) and c=='eeeae1':
  distance=y-1.261 if g==4 else y-.842-.105*np.clip((abs(x)-.037)/.114,0,1)
  extra.append(cut(g+24,I,D,W,distance))
 if g==2 and c in ('983237','b86061'):
  throat=X[0,I,2].mean(1)>-.09
  if throat.any():subset(g,'501820',I[throat],D,W);I=I[~throat]
 if g in (9,13,17,21,25):
  # Same rest-space envelope on all trim and seam pieces.
  fit=np.clip((y-.79)/.104,0,1)*np.clip((1.045-y)/.068,0,1)
  X[:,:,0]*=1-.012*fit
  X[:,:,2]-=.003*fit*np.clip((z+.015)/.074,0,1)
  coords(D,X)
 if c=='b87956':
  if g<2:relief(D,X,g)
  P=X[0,I].mean(1);a,h,b=P.T;a=abs(a)
  def tint(mask,color):
   global taken
   mask=mask&~taken
   if mask.any():print(color,mask.sum());subset(g,color,I[mask],D,W)
   taken|=mask
  taken=np.zeros(len(I),bool)
  if g<2:
   nails=taken.copy()
   for key,(A,B) in tips.items():
    if not key.startswith('toe' if g else 'finger') or ('-2.' if key.startswith('toe1') else '-3.') not in key:continue
    axis=np.subtract(B,A);axis/=np.linalg.norm(axis)
    n=np.array([0.,1.,0.] if g else [0.,0.,-1.] if key.startswith('finger1') else [np.sign(B[0]),0.,0.])
    n-=axis*(axis@n);n/=np.linalg.norm(n)
    t=P-B;u=t@axis;v=t@np.cross(axis,n);w=t@n
    size=1.25 if key.startswith('toe1') else .73 if g else 1.
    nails|=((u+.005*size)**2/.007**2+v*v/.0053**2<size*size)&(w>.002)&(w<.013)
   print('nail faces',g,nails.sum());tint(nails,'d29a88')
   if not g:
    tint(((a-.132)**2/.014**2+(h-1.397)**2/.027**2+(b+.049)**2/.033**2<1),'825039')
  if g==2:
   tint((((a-.010)/.0047)**2+((h-1.656)/.0038)**2+((b+.157)/.008)**2<1)|
        (((a-.073)/.008)**2+((h-1.67)/.006)**2+((b+.045)/.006)**2<1),'552b22')
  I=I[~taken]
 emit(g,c,I,D,W,m)
for args in extra:subset(*args)
aux.write(r.read());aux.close();o.write(bytes([255]));o.close()
