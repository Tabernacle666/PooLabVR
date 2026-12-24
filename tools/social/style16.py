"""Run after export.py, in the directory with the three Take 15 files."""
import numpy as np,struct
from math import pi
rng=np.random.default_rng(1616)
f=open('Lara15.bin','rb');f.read(4)
r=open('Lara15.rig','rb');r.read(4)
aux=open('Lara16.rig','wb');aux.write(b'R16A'+r.read(9*21*12))
o=open('Lara16.bin','wb');o.write(b'L16A')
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
  f=open('Lara15.face','rb');f.read(4);o.write(bytes([254]));o.close()
  o=open('Lara16.face','wb');o.write(b'F16A');continue
 if g==255:break
 c,m,v,n=struct.unpack('<3sBII',f.read(12));c=c.hex()
 I=np.fromfile(f,'<u2',n).reshape(-1,3)
 D=np.fromfile(f,'u1',[1,9,20,1][g%4]*v*9).reshape(-1,v,9)
 assert struct.unpack('<I',r.read(4))[0]==v
 W=np.fromfile(r,'u1',8*v).reshape(v,8)
 X=pos(D);x,y,z=X[0].T
 if g==0 and c in ('301911','1d100e','532e1d') and y.min()<1.3:g=24
 if c in ('139799','096c72','753657','f3f0ea'):
  # Move both layers of the neckline together, without moving the torso.
  z-=.021*np.exp(-((y-1.413)/.049)**2-(x/.083)**4)*np.clip((-z-.04)/.06,0,1)
  coords(D,X)
 if c=='ebe1cc':
  X[:,:,2]-=.0038;coords(D,X)
  mid=X[0,I].mean(1)
  gum=((mid[:,1]>1.639)|(mid[:,1]<1.616)|((mid[:,2]>-.129)&(abs(mid[:,0])<.016)))
  emit(g,'b86061',I[gum],D,W);I=I[~gum]
 if c=='983237':
  X[:,:,2]-=.005;coords(D,X)
 emit(g,c,I,D,W,m)
 if c=='139799':
  # Strapless jersey cut from the structured cotton panel.
  y=y.copy()
  edge=1.405-.008*np.cos(37*x)
  X[0,:,1]=np.minimum(y,edge+.008*np.tanh((y-edge)/.02));coords(D,X)
  tubeLayer=(I[(y[I].max(1)<1.419)],D.copy(),W.copy())

 if c=='835131' and g==9:
  denim=X.copy();denidx=I.copy();denw=W.copy()
  p=X[0,I].mean(1)
  keep=(p[:,1]<.973)&(p[:,1]>.815+.006*np.sin(p[:,0]*258))
  for sx,h in [(-.09,.893),(.081,.868)]:
   keep&=~((((p[:,0]-sx)/.036)**2+((p[:,1]-h+.003*np.sin(p[:,0]*145))/.012)**2<1)&(p[:,2]<-.074))
  denimLayer=(I[keep],D.copy(),W.copy())
I,D,W=denimLayer
sel,ind=np.unique(I,return_inverse=True)
emit(21,'85acc5',ind,D[:,sel],W[sel])
I,D,W=tubeLayer
sel,ind=np.unique(I,return_inverse=True)
emit(20,'efeee9',ind,D[:,sel],W[sel])
def norm(x):return x/np.maximum(1e-10,np.linalg.norm(x,axis=-1,keepdims=True))
def mesh(g,color,P,F,bone,metal=0):
 P=np.array(P);I=np.array(F);N=np.zeros_like(P)
 a,b,c=P[I].transpose(1,0,2)
 for k in range(3):np.add.at(N,I[:,k],np.cross(b-a,c-a))
 N=norm(N);N[np.linalg.norm(N,axis=1)<.1]=[0,0,-1]
 W=np.tile([bone,0,0,0,255,0,0,0],(len(P),1))
 if g in (28,32):
  t=np.clip((1.685-P[:,1])/.18,0,1)
  W[:,1]=249+(P[:,0]>0)*3+(np.arange(len(P))//144)%3
  W[:,5]=np.rint(255*t);W[:,4]=255-W[:,5]
 if bone==-1:
  near=np.array([np.argmin(np.sum((denim[0]-pt)**2,1)) for pt in P])
  W=denw[near];Q=P+denim[:,near]-denim[0,near]
 else:Q=P[None]
 D=np.zeros((len(Q),len(P),9),'u1');coords(D,Q)
 D[:,:,6:]=np.rint(N*127).astype('i1').view('u1')
 emit(g,color,I,D,W,metal)
def grid(P,F,A,closed=True):
 rows,cols,_=A.shape;b=len(P);P.extend(A.reshape(-1,3))
 for j in range(rows-1):
  for i in range(cols-int(not closed)):
   a=b+j*cols+i;e=b+j*cols+(i+1)%cols
   F.extend([[a,e,e+cols],[a,e+cols,a+cols]])
def tube(P,F,path,r,n=6):
 line=np.array(path);d=norm(np.gradient(line,axis=0))
 u=norm(np.cross(d,[0,0,1] if abs(d[0,2])<.91 else [1,0,0]));v=np.cross(d,u)
 a=np.arange(n)[None,:,None]*2*pi/n
 grid(P,F,line[:,None]+np.asarray(r).reshape(-1,1,1)*(np.cos(a)*u[:,None]+np.sin(a)*v[:,None]))
def ell(g,color,center,size,bone,metal=0):
 P=[];F=[]
 a=np.arange(28)*2*pi/28;t=np.linspace(-1.569,1.569,17)[:,None]
 grid(P,F,center+size*np.stack([np.cos(t)*np.sin(a),np.sin(t)+0*a,np.cos(t)*np.cos(a)],-1))
 mesh(g,color,P,F,bone,metal)
ell(0,'ad484f',[0,1.641,-.113],[.023,.005,.022],3)
ell(0,'b5585c',[0,1.632,-.094],[.0036,.009,.004],3)
for side in (-1,1):
 # Moist inner canthus and tear meniscus carried by the lower eyelid.
 ell(0,'bc7070',[side*.0169,1.692,-.135],[.0022,.0017,.0016],3)
 a=np.linspace(-1.24,1.27,36);P=[];F=[]
 tube(P,F,np.stack([side*.031+.016*np.sin(a),1.69385-.006*np.cos(a),-.129-.01368*np.cos(a)],1),.00035)
 mesh(0,'d8bdb0',P,F,28)
def front(x,y):
 a=denim[0];dist=(a[:,0]-x)**2+(a[:,1]-y)**2+(a[:,2]>0)
 return min(-.118,a[np.argsort(dist)[:10],2].min()-.002)
P=[];F=[]
for sx,h in [(-.09,.893),(.081,.868)]:
 for k in range(30):
  t=np.linspace(0,1,9);u=rng.uniform(-.03,.03)
  x=sx+u+.003*np.sin(t*4+k);y=h+.012-t*rng.uniform(.015,.042)
  tube(P,F,np.stack([x,y,front(sx+u,h)-.003*np.sin(t*2)],1),.00053,4)
 for k in range(7):
  x=np.linspace(sx-.038,sx+.038,13);y=h+.01-k*.003-.005*np.sin(np.linspace(0,pi,13))
  tube(P,F,[[u,v,front(u,v)] for u,v in zip(x,y)],.00048,4)
mesh(21,'f3eddb',P,F,-1)
P=[];F=[]
for k in range(20):
 y=.889+.003*k
 tube(P,F,[[-.004,y,front(0,y)],[.004,y,front(0,y)]],.00115)
mesh(21,'977958',P,F,-1,1)
ell(21,'ad8253',[0,.961,-.146],[.008,.008,.003],-1,1)
# Waistband with parallel topstitching, transferred to the posed jean.
a=np.linspace(0,2*pi,96,endpoint=False)
P=[];F=[]
def belt(h):
 return np.stack([.168*np.sin(a),h+0*a,-.028-.115*np.cos(a)],1)
grid(P,F,np.array([belt(.956),belt(.979)]))
mesh(21,'7094ae',P,F,-1)
P=[];F=[]
for h in [.959,.976]:
 path=belt(h);path[:,2]-=.0013
 tube(P,F,path,.00052,4)
mesh(21,'c9ab79',P,F,-1)
# Separate open flannel fronts, sleeves and turned lapels, left and right.
for side in (-1,1):
 g=36 if side<0 else 40
 P=[];F=[];rows=[]
 for h in np.linspace(1.515,.949,48):
  rx=np.interp(h,[.99,1.19,1.34,1.46,1.515],[.183,.168,.211,.175,.127])
  depth=np.interp(h,[.99,1.19,1.34,1.46,1.515],[.15,.204,.30,.182,.091])
  a=np.linspace(.495+.22*np.sin((h-1.18)*6),pi+.02,44)
  rows.append(np.stack([side*(rx+.004*np.sin(28*a+8*h))*np.sin(a),0*a+h,-np.where(np.cos(a)>0,depth,.102)*np.cos(a)],1))
 grid(P,F,np.array(rows),False)
 grid(P,F,np.array([[row[0]+[0,0,-.003],row[0]+[side*.028,0,-.011]] for row in rows[:18]]),False)
 # Shoulder yoke closes the top between the front and back panels.
 grid(P,F,np.array([[row,[row[0],1.535-.009*abs(row[0])/.13,row[2]*.42], [row[0],1.536-.009*abs(row[0])/.13,0.012]] for row in rows[0] if row[2]<.012]),False)
 grid(P,F,np.array([[[side*.058,1.542,-.04],[side*.104,1.535,-.068],[side*.138,1.514,-.071]],
                    [[side*.062,1.554,.014],[side*.104,1.54,.026],[side*.149,1.504,.029]],
                    [[side*.05,1.503,.066],[side*.086,1.51,.062],[side*.139,1.485,.04]]]),False)
 mesh(g,'9a5045',P,F,1)
 P=[];F=[]
 tube(P,F,[[side*.125,1.516,-.031],[side*.143,1.465,-.028],[side*.169,1.37,-.022],[side*.183,1.30,-.025]],[.036,.066,.061,.062],32)
 mesh(g,'9a5045',P,F,7 if side<0 else 13)
# Rounded shoulder cut and long waved cut. Taper large locks under fine strands.
for style in (7,8):
 for layer in range(3):
  P=[];F=[]
  for k in range(96):
   t=np.linspace(0,1,24);a=(k/95-.5)*4.16+rng.normal(0,.025);wave=rng.uniform(0,6.28)
   end=(1.546 if style==7 else 1.275)+rng.normal(0,.018)
   b=np.minimum(1,t/.39)*1.55
   radius=np.sin(b)*(.102+.014*layer/3+.012*np.sin(10*t+wave)*t)
   x=np.sin(a)*radius+(.008 if style==7 else .018)*t*np.sin(19*t+wave)
   y=1.694+.141*np.cos(b)-np.maximum(0,(t-.39)/.61)*(1.697-end)
   z=-.047+np.cos(a)*radius*1.12+np.clip((1.66-y)*1.35,0,.115)*np.cos(a*.69)
   tube(P,F,np.stack([x,y,z],1),(.016 if layer==0 else .003 if layer==1 else .00083)*(1-t**4*.96),6)
  mesh(style*4,['301911','44271c','65402e'][layer],P,F,3)
aux.write(r.read());aux.close();o.write(bytes([255]));o.close()
