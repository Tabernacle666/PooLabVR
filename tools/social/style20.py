"""Run beside Lara19.bin, Lara19.face and Lara19.rig with NumPy and SciPy."""
import numpy as np,struct
from math import pi
rng=np.random.default_rng(1919)
f=open('Lara19.bin','rb');f.read(4)
r=open('Lara19.rig','rb');r.read(4)
aux=open('Lara20.rig','wb');aux.write(b'R20A'+r.read(9*21*12))
o=open('Lara20.bin','wb');o.write(b'L20A')
def emit(g,c,I,D,W,m=0):
 assert len(W)<65536 and I.size<=600000 and W.shape==(len(D[0]),8)
 o.write(struct.pack('<B3sBII',g,bytes.fromhex(c),m,len(W),I.size))
 o.write(I.astype('<u2').tobytes());o.write(D.tobytes())
 aux.write(struct.pack('<I',len(W)));aux.write(W.astype('u1').tobytes())
def pos(D):return D[:,:,:6].copy().view('<i2')/16000
def coords(D,X):
 assert np.abs(X).max()<2
 D[:,:,:6]=np.rint(X*16000).astype('<i2').view('u1')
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
extra=[]
from scipy.spatial import cKDTree
def sub(g,c,F,D,W):
 ids,idx=np.unique(F,return_inverse=True)
 emit(g,c,idx,D[:,ids],W[ids])
def fibre(g,c,P,w,r):
 n,m,_=P.shape
 tang=unit(np.gradient(P,axis=1))
 u=unit(np.cross(tang,[.23,.17,1.]));v=unit(np.cross(u,tang))
 a=np.arange(3)*2*pi/3
 V=P[:,:,None,:]+(u[:,:,None,:]*np.cos(a)[None,None,:,None]+v[:,:,None,:]*np.sin(a)[None,None,:,None])*np.asarray(r).reshape(1,-1,1,1)
 F=grid(m,3)[None]+np.arange(n)[:,None,None]*3*m
 surface(g,c,[V.reshape(-1,3)],np.repeat(w.reshape(-1,8),3,axis=0),F.reshape(-1,3))
def navel(I,D,W,X):
 a,h,b=X[0,I].mean(1).T
 mask=(abs(a)<.024)&(abs(h-1.094)<.036)&(b<-.072)
 F=I[mask].astype(int);A=X.copy()
 for _ in range(3):
  edges=np.sort(F[:,[[0,1],[1,2],[2,0]]],axis=-1)
  ids,index=np.unique(edges.reshape(-1,2),axis=0,return_inverse=True)
  u,v,w=index.reshape(-1,3).T+A.shape[1]
  a,b,c=F.T
  F=np.array([[a,u,w],[b,v,u],[c,w,v],[u,v,w]]).transpose(0,2,1).reshape(-1,3)
  A=np.concatenate([A,A[:,ids].mean(2)],axis=1)
  W=np.vstack([W,W[ids[:,0]]])
 ids,index=np.unique(F,return_inverse=True);A=A[:,ids];F=index.reshape(-1,3)
 x,y,z=A[0].copy().T;dy=y-1.094
 rad=np.hypot(x/.006,dy/.011)
 depth=.009*np.exp(-rad**2*1.9)-.0015*np.exp(-((rad-1.04)/.26)**2)-.002*np.exp(-(x/.004)**2-((dy+.004)/.003)**2)
 A[:,:,2]+=depth
 for pick,col in [(rad[F].mean(1)<.52,'8f493b'),(rad[F].mean(1)>=.52,'b87956')]:
  surface(1,col,A,W[ids],F[pick])
 return I[~mask]
def wool(n,m,mapper):
 # Continuous open stitches with a second, interlocking course.
 for j,c in enumerate(['204337','d8c5a0']):
  u=np.arange(n)[:,None]/n
  t=np.linspace(0,m,4*m+1)[None,:]
  theta=2*pi*(u+((.54-j*1.08)*np.cos(pi*t)+j*.5)/n)
  h=np.broadcast_to((t+.18*np.sin(2*pi*t)+j*.24)/m,theta.shape)
  P,w=mapper(theta,h,.0015*np.sin(pi*t+j*pi))
  fibre(36,c,P,w,.0031 if j==0 else .0024)
def sweater():
 def torso(a,t,over):
  h=1.208+.319*t
  def interp(values):return np.interp(h,[1.208,1.254,1.337,1.40,1.465,1.53],values)
  width=interp([.155,.17,.176,.173,.168,.074])
  front=interp([.158,.207,.22,.198,.122,.093])
  back=interp([.068,.071,.074,.076,.067,.042])
  p=np.stack([(width+over)*np.cos(a),h,(front+back+2*over)*.5*np.sin(a)+(back-front)*.5],-1)
  # Front follows the actual white top, including the sides of each cup.
  near,ix=frontTree.query(p[:,:,:2],k=16)
  envelope=(frontCloud[ix,2]+.66*near).min(2)-.014+over
  p[:,:,2]=np.where(np.sin(a)<0,np.minimum(p[:,:,2],envelope),p[:,:,2])
  return p,topW[cKDTree(top).query(p)[1]]
 wool(46,16,torso)
 for sign in [-1,1]:
  def sleeve(a,t,over):
   h=1.012+.509*t
   def interp(values):return np.interp(h,[1.012,1.1,1.21,1.3,1.396,1.46,1.5],values)
   x=interp([.201,.194,.184,.163,.145,.137,.115])
   z=interp([-.113,-.066,-.03,-.023,-.022,-.018,-.017])
   r=interp([.034,.046,.052,.056,.061,.063,.044])+over
   p=np.stack([sign*(x+r*np.cos(a)),h,z+r*np.sin(a)],-1)
   f=np.clip((h-1.164)/.102,0,1)
   w=np.zeros((*h.shape,8),int);w[:,:,0]=7 if sign<0 else 13;w[:,:,1]=w[:,:,0]+1
   w[:,:,4]=np.round(255*f);w[:,:,5]=255-w[:,:,4]
   return p,w
  wool(17,23,sleeve)
while True:
 g=f.read(1)[0]
 if g==254:
  f=open('Lara19.face','rb');f.read(4);continue
 if o.name=='Lara20.bin' and o.tell()>10900000:
  o.write(bytes([254]));o.close()
  o=open('Lara20.face','wb');o.write(b'F20A')
 if g==255:break
 c,m,v,n=struct.unpack('<3sBII',f.read(12));c=c.hex()
 I=np.fromfile(f,'<u2',n).reshape(-1,3)
 D=np.fromfile(f,'u1',[1,9,21,1][g%4]*v*9).reshape(-1,v,9)
 assert struct.unpack('<I',r.read(4))[0]==v
 W=np.fromfile(r,'u1',8*v).reshape(v,8)
 X=pos(D);x,y,z=X[0].T
 if g==0 and v in (28226,13504,8928):continue
 if g==0 and v==344:
  for sign in [-1,1]:
   p=X[0,x*sign>0]
   u=np.linspace(.012,.055,150)+rng.normal(0,.00018,150)
   q=np.abs(sign*p[:,0,None]-u)
   mean=np.exp(-(q/.0015)**2);mean/=mean.sum(0)
   C=(p.T@mean).T
   t=np.linspace(0,1,5)[None,:,None]
   C[:,1]+=rng.normal(0,.00061,len(u));C[:,2]-=.0006
   tip=np.stack([sign*(.001+u*.052),(.056-u)*.102-.0012,np.zeros(len(u))],1)
   P=C[:,None]+t*tip[:,None]+np.sin(pi*t)*[0,.0006,-.00042]
   fibre(0,'502c1a',P,binding(len(u)*5,25 if sign<0 else 26),np.linspace(.00031,.000065,5))
  continue
 if g==0 and v==34428:
  V=X[0].reshape(-1,38,3,3);p=V.mean(2)
  t=np.linspace(0,1,38)[None,:,None]
  direction=unit(p-[0,1.68,-.045])
  side=unit(np.cross(np.gradient(p,axis=1),direction))
  phase=rng.uniform(0,2*pi,(len(p),1,1))+t*rng.uniform(13,35,(len(p),1,1))
  lift=np.sin(pi*t)**.77
  p+=lift*(direction*(rng.uniform(.002,.025,(len(p),1,1))+.004*np.cos(phase))+side*.005*np.sin(phase))
  p[:,:,0]*=1-.65*np.exp(-(p[:,:,0]/.016)**2)
  fibre(0,c,p,binding(p.size//3,3),.00038+.00034*np.sin(pi*t))
  if c=='502c1a':
   fibre(0,'44271c',p[:127]+lift*(direction[:127]*.012+side[:127]*.009*np.sin(phase[:127]*1.4)),binding(127*38,3),.00033)
  continue
 if g==0 and v in (54388,376,1216,8736):
  t=np.clip((1.693-y)/.36,0,1);s=np.sign(x.mean())
  mid=s*(.052+.043*t+.006*np.sin(17*t))
  X[0,:,0]=mid+1.31*(x-mid)+s*.009*t
  X[0,:,2]+=.004*np.sin(26*t)+.004*t
  coords(D,X)
 if c=='4e3123':
  # Keep the hairs inside each duct, beyond the outer rim.
  X+=([0,.004,.003] if y.mean()<1.662 else [-np.sign(x.mean())*.006,0,-.0015])
  coords(D,X)
 if c=='825039':
  emit(0,'b87956',I,D,W)
  p=X[0,I].mean(1);ids=rng.choice(len(p),236)
  t=np.linspace(0,1,5)[None,:,None]
  delta=rng.normal(0,.0018,(len(ids),1,3))+[0,-.006,0]
  N=unit(D[0,I[ids],6:].view('i1').mean(1))
  P=p[ids,None,:]+delta*t+N[:,None,:]*(.0026*np.sin(t*2.6))
  fibre(0,'502c1a',P,np.repeat(W[I[ids,0]],5,0),np.linspace(.00016,.000065,5))
  continue
 if g==1 and c=='b87956':
  I=navel(I,D,W,X)
  sole=(y[I].mean(1)<.049)&(D[0,I,7].view('i1').mean(1)<-18)
  sub(1,'da997a',I[sole],D,W);I=I[~sole]
 if c=='d29a88':
  for k,col in enumerate(['e5bab0','138081','9e2235','69405a','e1d6cb','183567','ed3379','79233d','27523f'],1):
   emit(4*k+g,col,I,D,W)
  continue
 if g==0 and v==80 and c in ('bd6668','af555c','723039','491e28','2a1019'):continue
 if g==20 and c=='efeee9':
  extra.append((36,c,I,D,W))
  frontCloud=X[0,z<-.06];frontTree=cKDTree(frontCloud[:,:2])
 if g==33:extra.append((37,c,I,D,W))
 if g==32 and c=='75233e':top=X[0];topW=W
 emit(g,c,I,D,W,m)
for part in extra:emit(*part)
sweater()
theta=np.arange(40)*pi/20
for k,(y,z,w,h,angle,neck) in enumerate([(1.621,-.124,.031,.018,0,0),(1.621,-.095,.027,.018,0,0),(1.618,-.075,.018,.015,.36,0),(1.605,-.047,.011,.011,1.21,.24),(1.574,-.033,.009,.009,1.57,.73),(1.543,-.023,.009,.009,1.57,1),(1.51,-.019,.009,.009,1.57,1)]):
 ring=np.stack([w*np.cos(theta),y+h*np.sin(theta)*np.cos(angle),z+h*np.sin(theta)*np.sin(angle)],1)
 weights=binding(40,3);weights[:,1]=2;weights[:,5]=round(255*neck);weights[:,4]=255-weights[:,5]
 if k:surface(0,'bd6668' if k<3 else 'af555c',[np.vstack([prev,ring])],np.vstack([pw,weights]),grid(2,40)[:,::-1])
 prev,pw=ring,weights
aux.write(r.read());aux.close();o.write(bytes([255]));o.close()
