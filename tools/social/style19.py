"""Run beside Lara18.bin, Lara18.face and Lara18.rig with NumPy and SciPy."""
import numpy as np,struct
from math import pi
rng=np.random.default_rng(1818)
f=open('Lara18.bin','rb');f.read(4)
r=open('Lara18.rig','rb');r.read(4)
aux=open('Lara19.rig','wb');aux.write(b'R19A'+r.read(9*21*12))
o=open('Lara19.bin','wb');o.write(b'L19A')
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
def canal(F,D,W,origin,scale,depth):
 # Extrude the actual cut edge through every facial sample.
 A=pos(D);mid=A[0,F].mean(1)
 inside=np.sum(((mid-origin)/scale)**2,axis=1)<1
 assert inside.any(),origin
 edges=np.vstack([F[inside][:,[i,(i+1)%3]] for i in range(3)])
 _,ix,count=np.unique(np.sort(edges,axis=1),axis=0,return_index=True,return_counts=True)
 ids,E=np.unique(edges[ix[count==1]],return_inverse=True);E=E.reshape(-1,2)
 rim=A[:,ids];centre=rim.mean(1,keepdims=True)
 path=[];n=len(ids)
 for t in [0,.12,.29,.56,.85,1]:
  path.append(centre+(rim-centre)*(1-.999*t**2)+t*np.array(depth)+[0,.001*np.sin(pi*t),0])
 for j in range(5):
  a,b=E.T
  surface(2,['985844','733b32','512328','31161b','180e11'][j],np.concatenate(path[j:j+2],1),np.tile(W[ids],(2,1)),np.vstack([np.stack([a,b,a+n],1),np.stack([b,b+n,a+n],1)]))
 # Tapered hairs, rooted just inside the duct and following facial motion.
 hairs=[];weights=[];faces=[]
 for i in range(24):
  a,b=E[i%len(E)];u=rng.random()
  root=path[1][:,a]*u+path[1][:,b]*(1-u)
  direction=(path[2].mean(1)-root)*rng.uniform(.18,.53)
  ortho=unit(np.cross(direction,[0,0,1]));side=unit(np.cross(ortho,direction))
  for t in [0,.55,1]:
   for theta in np.arange(3)*2*pi/3:
    hairs.append(root+t*direction+.000115*(1-t*.74)*(ortho*np.cos(theta)+side*np.sin(theta)))
    weights.append(W[ids[a]])
  faces.extend(grid(3,3)+9*i)
 surface(2,'4e3123',np.stack(hairs,axis=1),np.array(weights),faces)
 return F[~inside]
while True:
 g=f.read(1)[0]
 if g==254:
  f=open('Lara18.face','rb');f.read(4);o.write(bytes([254]));o.close()
  o=open('Lara19.face','wb');o.write(b'F19A');continue
 if g==255:break
 c,m,v,n=struct.unpack('<3sBII',f.read(12));c=c.hex()
 I=np.fromfile(f,'<u2',n).reshape(-1,3)
 D=np.fromfile(f,'u1',[1,9,21,1][g%4]*v*9).reshape(-1,v,9)
 assert struct.unpack('<I',r.read(4))[0]==v
 W=np.fromfile(r,'u1',8*v).reshape(v,8)
 X=pos(D);x,y,z=X[0].T
 if g==2 and c=='552b22':
  old=X[0,I];continue
 if g==2 and c=='b87956':
  from scipy.spatial import cKDTree
  distance,rest=cKDTree(X[0]).query(old)
  assert distance.max()<.00001
  I=np.vstack([I,rest])
  for side in [-1,1]:
   I=canal(I,D,W,[side*.078,1.668,-.042],[.006,.0048,.004],[-side*.021,.001,-.005])
   I=canal(I,D,W,[side*.009,1.655,-.158],[.0033,.0027,.004],[side*.001,.011,.010])
 if g==0 and v in (54388,1216,8736,376) and z.mean()>.044:
  for sign in [-1,1]:
   q=X.copy();t=np.clip((1.693-y)/.36,0,1)
   q[0,:,0]=sign*(.052+.043*t+.006*np.sin(17*t))+.68*x
   q[0,:,2]=.08+.69*(z-.08)-.028*(1-t)
   B=D.copy();coords(B,q)
   extra.append((0,('74432c' if v==8736 else '44271c'),I,B,W))
  continue
 if g==0 and v==34428:
  if c=='301911':continue
  paths=X[0].reshape(-1,38,3,3).mean(2)
  u=np.linspace(0,1,38)[None,:,None]
  out=unit(paths-[0,1.68,-.046]);cross=unit(np.cross(np.gradient(paths,axis=1),out))
  ang=rng.uniform(0,6.28,(len(paths),1,1))+u*28
  paths+=np.sin(pi*u)*(.007*out+.0045*(np.cos(ang)*cross+np.sin(ang)*out))
  radius=(.00018+.00024*np.sin(pi*u))
  V=np.stack([paths+radius*cross,paths-radius*cross,paths+radius*out],2).reshape(-1,3)
  surface(0,dict(zip(['372016','44271c','532e1d'],['502c1a','74432c','b07b46']))[c],[V],W,I)
  continue
 if g==0 and v==52480:continue
 if g==8 and c in ('139799','096c72'):extra.append((32,'75233e' if c=='139799' else 'efeee9',I,D,W))
 if g==13:
  a=X.copy()
  for sign in [-1,1]:
   mask=(x*sign>0)&(y<.63)
   for row in a:
    centre=row[mask].mean(0)
    row[mask,0]+=(row[mask,0]-centre[0])*.23*np.clip((.63-y[mask])/.43,0,1)
  B=D.copy();coords(B,a);extra.append((33,'567397',I,B,W))
 emit(g,c,I,D,W,m)
for e in extra:emit(*e)
# Buccal lining joins a curved pharynx behind the existing palate and tongue.
theta=np.arange(40)*2*pi/40
for k,(y,z,w,h) in enumerate([(1.621,-.124,.031,.018),(1.621,-.095,.027,.018),(1.618,-.075,.018,.015),(1.605,-.062,.013,.012),(1.575,-.059,.008,.006),(1.55,-.058,.0001,.0001)]):
 angle=max(0,k-2)*pi/6
 ring=np.stack([w*np.cos(theta),y+h*np.sin(theta)*np.cos(angle),z+h*np.sin(theta)*np.sin(angle)],1)
 if k:surface(0,['','bd6668','af555c','723039','491e28','2a1019'][k],[np.vstack([prev,ring])],binding(80,3),grid(2,40)[:,::-1])
 prev=ring
aux.write(r.read());aux.close();o.write(bytes([255]));o.close()
