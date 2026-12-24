# blender -b art/social/Lara-Marche09.blend -P tools/social/export.py
import bpy as b, numpy as np, struct
from mathutils import Vector as V, Quaternion
from math import sqrt
S=b.context.scene;S.frame_set(1)
R=b.data.objects['Lara | Pose Mode'];P=R.pose.bones
body=b.data.objects['Lara | étude anatomique']
R.animation_data_clear()
short=b.data.objects['02 | Short']
short.data.shape_keys.animation_data_clear()
for k in short.data.shape_keys.key_blocks:k.value=0
short.modifiers[0].show_viewport=True
for o in S.objects:
 if o.type=="MESH":
  for m in o.modifiers:
   if m.type=="SUBSURF":m.levels=min(1,m.levels)
 if o.type=='CURVE':
  o.data.bevel_resolution=1 if o.name.startswith(('Lacet','Œillet')) else 0
  if o.name.startswith('Lacet'):
   o.data.materials[0]=b.data.materials['Suède']
   o.data.bevel_depth=.00265
   for sp in o.data.splines:
    for i,p in enumerate(sp.points):p.co.y-=.005 if i==1 else .003
  o.data.resolution_u=2
  if 'Mèches' in o.name:
   for i,sp in enumerate(list(o.data.splines)):
    sp.resolution_u=1
 if o.name.startswith(('MakeHuman','02 |','03 |')):
  for m in o.modifiers:
   if m.type=='SUBSURF':m.levels=0
def rotate(n,q):
 p=P[n];r=p.bone.matrix_local.to_quaternion();p.rotation_mode='QUATERNION';p.rotation_quaternion=r.inverted()@q@r
def pos(n):return P[n].bone.head_local
def sit(t):
 for side,sg in [('.L',1),('.R',-1)]:
  a,k,f=[n+side for n in ('upperleg01','lowerleg01','foot')]
  h=pos(a);ank=V((.102*sg,-.025-.383*t,.078+.305*t))
  axis=ank-h;d=axis.length;axis.normalize()
  l=(pos(k)-h).length;r=(pos(f)-pos(k)).length
  mid=(d*d+l*l-r*r)/(2*d);pole=V((.036*sg,-1,0));pole=(pole-axis*axis.dot(pole)).normalized()
  knee=h+axis*mid+pole*sqrt(max(0,l*l-mid*mid))
  u=(pos(k)-h).rotation_difference(knee-h);v=(pos(f)-pos(k)).rotation_difference(ank-knee)
  rotate(a,u);rotate(k,u.inverted()@v);rotate(f,v.inverted())
for side in (".L",".R"):
 a=P["lowerarm01"+side];q=a.bone.matrix_local.to_quaternion();a.rotation_quaternion=q.inverted()@Quaternion((1,0,0),-.31)@q@a.rotation_quaternion
def data(o):
 ob=o.evaluated_get(b.context.evaluated_depsgraph_get());m=ob.to_mesh()
 m.calc_loop_triangles()
 def read(arr,key,n,dt):
  x=np.empty(len(arr)*n,dtype=dt);arr.foreach_get(key,x);return x.reshape(-1,n)
 w=np.array(ob.matrix_world)
 x=read(m.vertices,'co',3,'f')@w[:3,:3].T+w[:3,3]
 n=read(m.vertices,'normal',3,'f')@np.linalg.inv(w[:3,:3]);n/=np.maximum(1e-6,np.linalg.norm(n,axis=1)[:,None])
 f=read(m.loop_triangles,'vertices',3,'i');mi=read(m.loop_triangles,'material_index',1,'i').ravel()
 ob.to_mesh_clear()
 return x,n,f,mi
palette={'Argile | étude':'b87956','Terre rose':'a64740','Châtain':'301911','Ombre':'1d100e','Reflet':'532e1d','Pupille':'090603','Iris':'6a461b','Porcelaine':'e0dad0','Laiton':'c28f49','Suède':'643e28','Cuir':'372219','Sergé brun':'835131','Ourlet':'633821','Jersey turquoise':'139799','Biais':'096c72','Caoutchouc':'191515','Fil ciré':'ad8156','Langue':'983237','Ivoire':'ebe1cc'}
out=open('Lara15.bin','wb');out.write(b'L15A')
# Per-part bindings are shared by every pose and viseme.
import math
aux=open('Lara15.rig','wb')
aux.write(b'R15A')
def point(v):
 x,y,z=R.matrix_world@v
 return [-x,z,y]
for j in range(9):
 sit(j/8);b.context.view_layer.update()
 def head(s):return point(P[s].head)
 joints=[[0,1.01,0],[0,1.17,0],head('neck01'),head('head')]
 for side in ['.L','.R']:
  joints.extend(head(n+side) for n in ['upperleg01','lowerleg01','foot','upperarm01','lowerarm01','wrist'])
 joints.extend([[0,1.636-k*.098,.105+.017*k] for k in range(5)])
 print('joints',j,np.round(joints,3).tolist() if j==0 else joints[5])
 aux.write(np.array(joints,'<f').tobytes())
sit(0)
def binding(s):
 side=6 if s.endswith('.R') else 0
 for i,key in enumerate(('upperleg','lowerleg','foot','upperarm','lowerarm','wrist')):
  if s.startswith(key):return 4+side+i
 if s.startswith('toe'):return 6+side
 if s.startswith(('finger','metacarpal')):return 9+side
 if s.startswith(('root','pelvis','spine05','spine04')):return 0
 if s.startswith(('spine','clavicle','shoulder','breast')):return 1
 if s.startswith('neck'):return 2
 return 3
from mathutils.kdtree import KDTree
def weights(o,x):
 ob=o.evaluated_get(b.context.evaluated_depsgraph_get());m=ob.to_mesh()
 names=[binding(g.name) if g.name in P else -1 for g in o.vertex_groups]
 w=np.zeros((len(x),45),'f')
 if names:
  for v in m.vertices:
   for g in v.groups:
    if names[g.group]>=0:w[v.index,names[g.group]]+=g.weight
 ob.to_mesh_clear()
 w[w.sum(1)<.001,binding(o.parent_bone)]=1
 if o.name.startswith(('01 |','02 |')):
  # GN trim has no retained vertex groups. Bind to the reference body before posing.
  near=np.array([tree.find(v)[1] for v in x])
  w[:]=0
  for col in range(4):w[np.arange(len(w)),bodyweights[near,col]]+=bodyweights[near,col+4]/255.
  if o.name.startswith('01 |'):
   w[:]=0;w[:,1]=1
  else:
   keep=w[:,[0,4,10]].copy();w[:]=0;w[:,[0,4,10]]=keep;w[:,0]+=np.maximum(0,1-w.sum(1))
 if o.name.startswith(('Ceinture','Passant','Boucle','Ardillon','Piqûre')):
  w[:]=0;w[:,0]=1
 if o.name.startswith('Eye.'):
  w[:]=0;w[:,21+int(o.name.endswith('R'))]=1
  print('eye',o.name,x.mean(0))
 if o.name=='Sourcils':
  w[:]=0;w[np.arange(len(x)),np.where(x[:,0]>0,25,26)]=1
 if o.name.startswith(('Tresse','Attache')):
  print(o.name,x.min(0),x.max(0))
  a=np.clip((1.636-x[:,2])/.098-.5,-1,3.999)
  i=np.floor(a).astype(int);w[:]=0;rows=np.arange(len(x))
  w[rows,np.where(i<0,3,i+16)]=1-(a-i);w[rows,i+17]=a-i
 if o in (body,b.data.objects['01 | Crop top']):
  xx,y,z=x.T
  r=np.clip((1.52-z)/.13,0,1)*np.clip((z-1.16)/.11,0,1)*np.clip((-y-.015)/.095,0,1)
  w[:,23]=w[:,1]*r;w[:,1]-=w[:,23]
  if o==body:
   r=np.exp(-((z-1.65)/.022)**2-((np.abs(xx)-.045)/.018)**2)*np.clip((-y-.085)/.035,0,1)
   w[:,24]=w[:,3]*r;w[:,3]-=w[:,24]
   def share(src,dst,mask):
    w[:,dst]=w[:,src]*mask;w[:,src]-=w[:,dst]
   for side in range(2):
    share(3,29+side,np.exp(-((xx-(1-2*side)*.011)/.007)**2-((z-1.655)/.006)**2)*np.clip((-y-.132)/.015,0,1))
   share(3,31,np.exp(-(xx/.026)**4-((z-1.622)/.009)**2)*np.clip((-y-.12)/.019,0,1)*np.clip((1.63-z)/.004,0,1))
   for j in range(2):
    share(2,32+j,np.exp(-(xx/.017)**2-((z-1.519-.032*j)/.021)**2)*np.clip((-y-.017)/.022,0,1))
   for j,src in enumerate([8,14,5,11]):
    height=1.212 if j<2 else .578
    share(src,34+j,np.exp(-((z-height)/.031)**2)*(.5+.5*np.cos(315*(z-height)+35*xx)))
   for side in range(2):
    sign=1-2*side
    share(3,38+side,np.exp(-((xx-.073*sign)/.014)**2-((z-1.65)/.017)**2-((y+.037)/.029)**2))
    share(3,40+side,np.exp(-((xx-.042*sign)/.025)**2-((z-1.65)/.023)**2-((y+.118)/.035)**2))
    share(3,43+side,np.exp(-((xx-.076*sign)/.015)**2-((z-1.698)/.022)**2-((y+.044)/.032)**2))
   jaw=np.clip((1.632-z)/.011,0,1)*np.clip((z-1.568)/.021,0,1)*np.clip((-y-.06)/.043,0,1)
   for source in (3,24,31):
    w[:,42]+=w[:,source]*jaw;w[:,source]*=1-jaw
 if o.name.startswith('MakeHuman'):
  jaw=np.clip((1.63-x[:,2])/.004,0,1) if 'Dents' in o.name else np.ones(len(x))
  w*=1-jaw[:,None];w[:,42]=jaw
 ids=np.argsort(-w,axis=1)[:,:4];v=np.take_along_axis(w,ids,1)
 return np.column_stack((ids,np.rint(255*v/v.sum(1)[:,None]))).astype('u1')

ref=data(body)[0];tree=KDTree(len(ref))
for i,pt in enumerate(ref):tree.insert(pt,i)
tree.balance();bodyweights=weights(body,ref)
def write(group,o,D,mask,custom=None,tag=None):
 x,n,f,mi=D[0]
 w=weights(o,x) if custom is None else custom
 for i in np.unique(mi[mask]):
  ids,idx=np.unique(f[mask&(mi==i)],return_inverse=True)
  name=tag or o.data.materials[i].name
  aux.write(struct.pack("<I",len(ids)));aux.write(w[ids].tobytes())
  out.write(struct.pack('<B3sBII',group,bytes.fromhex(palette[name]),int(name=='Laiton'),len(ids),idx.size))
  assert len(ids)<65536,(o.name,len(ids))
  out.write(idx.astype('<u2').tobytes())
  for j,(xx,nn,ff,_) in enumerate(D):
   # Same polygon corners, fixed triangulation for all samples
   q=np.rint(xx[ids][:,[0,2,1]]*[-16000,16000,16000])
   assert abs(q).max()<32768
   out.write(np.column_stack((np.ascontiguousarray(q,dtype='<i2').view('u1'),np.rint(nn[ids][:,[0,2,1]]*[-127,127,127]).astype('i1').view('u1'))).tobytes())
def full(g,o,D):write(g,o,D,np.ones(len(D[0][2]),bool))
sit(0)
for o in S.objects:
 if o.type=="MESH":
  for m in o.modifiers:
   if m.type=="SUBSURF":m.levels=min(1,m.levels)
 if o.hide_render or o.type not in ['MESH','CURVE'] or o.name=='Plateau' or o in [body,short] or o.name.startswith('MakeHuman'):continue
 g=3 if o.name.startswith(('Semelle','Trépointe','Rangers','Col','Lacet','Œillet')) else 0
 if o.name.startswith(('01 |','Paupières')):continue
 if g==3 or o.name.startswith(('03 |','Ceinture','Passant','Ardillon','Boucle','Piqûre')):g+=8
 D=data(o)
 if o.name.startswith('Eye.'):D[3][:]=0
 if 'Mèches' in o.name and len(D[0])>62000:
  for start in range(0,len(D[2]),18000):
   m=np.arange(len(D[2]));write(g,o,[D],(m>=start)&(m<start+18000))
  continue
 if g==3 and o.name=='Semelle':print('sole',D[0].min(0))
 full(g,o,[D])
legs=[];pants=[]
for j in range(9):
 sit(j/8);legs.append(data(body));pants.append(data(short))

sit(0)

faces=[];teeth=[];tongue=[]
keys=body.data.shape_keys.key_blocks
for j,angle in enumerate([0,.22,.115,.045,.142,.045,.087,0,.045,.12,.028,.05,.425,.205]):
 for i,k in enumerate(keys):k.value=float(i==(1 if j==12 else 3 if j==13 else j) and j!=0)
 rotate('jaw',Quaternion((1,0,0),angle));rotate('tongue03',Quaternion((1,0,0),-.35 if j==9 else 0))
 faces.append(data(body));teeth.append(data(b.data.objects['MakeHuman | Dents']));tongue.append(data(b.data.objects['MakeHuman | Langue']))
 teeth[-1][0][:,1]-=.0012
 if j>=12:
  xx=faces[-1][0];u,v,h=ref.T
  a=np.exp(-((np.abs(u)-.023)/.012)**2-((h-1.629)/.019)**2)*np.clip((-v-.112)/.025,0,1)
  xx[:,0]+=np.sign(u)*a*(.004 if j==12 else .007)
  xx[:,2]+=a*(.001 if j==12 else .009)
  if j==12:
   rim=np.exp(-(u/.026)**4-((h-1.628)/.015)**2)*np.clip((-v-.123)/.02,0,1)
   xx[:,2]+=rim*np.where(xx[:,2]<1.622,-.004,.002)
# Six intermediate mouth openings, matching dentition and tongue.
for seq in (faces,teeth,tongue):
 for a in np.arange(1,7)/7:
  A,B=seq[0],seq[12];N=A[1]*(1-a)+B[1]*a
  seq.append((A[0]*(1-a)+B[0]*a,N/np.maximum(1e-9,np.linalg.norm(N,axis=1)[:,None]),A[2],A[3]))
for o,D in [(b.data.objects['MakeHuman | Dents'],teeth),(b.data.objects['MakeHuman | Langue'],tongue)]:full(2,o,D)
x,n,f,_=legs[0]
def changed(D):return np.any(np.max([np.linalg.norm(d[0]-x,axis=1) for d in D],axis=0)[f]>1e-6,axis=1)
a=changed(legs);c=changed(faces);print(len(f),sum(a),sum(c),sum(a&c));assert not (a&c).any()
a0=a
palette.update(Coton='eeeae1',Lid='bd835f',Cils='281814')
# Clip the cotton pattern on the rest surface. Barycentric edge points and
# transferred four-bone weights stay attached across all seated samples.
# Simulation grids. Store the posed targets and barycentric render bindings.
panels={}
def panel(ds,W,first,cols,rows,u,v,mask,skirt=False):
 u=u[mask]%cols;v=np.clip(v[mask],0,rows-1.00001)
 i=u.astype(int);j=v.astype(int);a=u-i;d=v-j
 ids=np.stack([j*cols+i,j*cols+(i+1)%cols,(j+1)*cols+i,(j+1)*cols+(i+1)%cols],axis=1)
 wt=np.stack([(1-a)*(1-d),a*(1-d),(1-a)*d,a*d],axis=1)
 if first not in panels:
  points=[]
  for row in range(rows):
   for col in range(cols):
    du=np.minimum(abs(u-col),cols-abs(u-col))
    nearest=np.argmin(du**2+(v-row)**2)
    idx=np.flatnonzero(mask)[nearest]
    points.append(idx)
  points=np.array(points)
  pos=np.stack([ds[min(j,len(ds)-1)][0][points][:,[0,2,1]]*[-1,1,1] for j in range(9)])
  panels[first]=(pos.astype('<f'),W[points].copy())
 W[mask,:4]=first+ids
 W[mask,4:]=np.rint(255*wt)
def garment(field,group,tag,kit,gap):
 ids={};verts=[];faces2=[];edge=[]
 def add(i,j):
  if field[i]>=0 and field[j]>=0:j=i
  a,d=sorted((i,j));key=(a,d)
  if key not in ids:
   ids[key]=len(verts);verts.append((a,d,0 if a==d else field[a]/(field[a]-field[d])))
  return ids[key]
 for tri in f[field[f].max(1)>=0]:
  poly=[]
  for i,j in zip(tri,np.roll(tri,-1)):
   if field[i]>=0:poly.append(add(i,i))
   if (field[i]>=0)!=(field[j]>=0):poly.append(add(i,j))
  for i in range(2,len(poly)):faces2.append([poly[0],poly[i-1],poly[i]])
 F=np.array(faces2);A,B,T=np.array(verts).T;A=A.astype(int);B=B.astype(int);T=T[:,None]
 def interp(x):return x[A]*(1-T)+x[B]*T
 W=np.zeros((len(x),45))
 for k in range(4):W[np.arange(len(x)),bodyweights[:,k]]=bodyweights[:,k+4]
 W=interp(W);idx=np.argsort(-W,axis=1)[:,:4];w=np.take_along_axis(W,idx,axis=1)
 skin=np.column_stack((idx,np.rint(255*w/w.sum(1)[:,None]))).astype('u1')
 # Return each hem to the surface instead of leaving an open shell.
 boundary=np.unique(np.sort(np.concatenate([F[:,[0,1]],F[:,[1,2]],F[:,[2,0]]]),axis=1),axis=0,return_counts=True)
 edges=boundary[0][boundary[1]==1];rim=np.unique(edges);inside=np.zeros(len(A),int)
 inside[rim]=np.arange(len(rim))+len(A)
 side=np.vstack((np.column_stack((edges,inside[edges[:,1]])),np.column_stack((edges[:,0],inside[edges[:,1]],inside[edges[:,0]]))))
 shell=np.vstack((F,side))
 skin=np.vstack((skin,skin[rim]))
 ds=[]
 for pos,norm,_,_ in (legs if group else legs[:1]):
  N=interp(norm);surface=interp(pos);V=surface+N*gap
  u,v,h=V.T
  if tag=='Coton':
   V+=N*(.0011*np.exp(-((h-(1.253 if group==0 else .989))/.006)**2)+.00065*np.exp(-((np.abs(u)-.065)/.029)**2)*np.exp(-((h-1.338)/.022)**2))[:,None]
  if group==0:
   # Limited fabric tension at the centre, fading before the neckline.
   tension=np.exp(-(u/.046)**2)*np.clip((-v-.045)/.05,0,1)
   tension*=np.clip((h-1.25)/.04,0,1)*np.clip((1.403-h)/.045,0,1)
   V[:,1]-=tension*(.022 if kit in (8,12) else .011)
  if kit in (8,12):
   folds=.0013*(1+np.sin(280*h+37*np.abs(u)+14*v))
   V+=N*folds[:,None]*np.exp(-((h-(.931 if group else 1.266))/.049)**2)[:,None]
  if tag=='Flanelle':
   X,Y,Z=interp(x).T
   folds=np.exp(-((Z-.55)/.07)**2)+np.exp(-((Z-.17)/.054)**2)
   V+=N*(.0017+.0014*folds*(1+np.sin(166*Z+24*X+31*Y))+.0014*np.exp(-((Z-1.01)/.008)**2))[:,None]
  if tag=='Flanelle':
   # Relax panel interiors away from body topology while keeping the waistband and cuffs.
   interior=np.ones(len(V));interior[rim]=0
   for _ in range(4):
    acc=np.zeros_like(V);counts=np.zeros(len(V))
    for k in range(3):
     np.add.at(acc,F[:,k],V[F[:,(k+1)%3]])
     np.add.at(counts,F[:,k],1)
    V+=(acc/np.maximum(1,counts[:,None])-V)*(.32*interior)[:,None]
   V+=N*np.maximum(0,.003-np.sum((V-surface)*N,axis=1))[:,None]
  normals=np.zeros_like(V);cross=np.cross(V[F[:,1]]-V[F[:,0]],V[F[:,2]]-V[F[:,0]])
  for k in range(3):np.add.at(normals,F[:,k],cross)
  N=normals/np.maximum(1e-10,np.linalg.norm(normals,axis=1)[:,None])
  ds.append((np.vstack((V,surface[rim]-.0004*N[rim])),np.vstack((N,N[rim])),shell,np.zeros(len(shell),int)))
 if tag=='Flanelle':
  X,Y,Z=ds[0][0].T
  for k in range(2):
   sign=1 if k else -1
   u=np.arctan2(X-sign*.092,-Y-.05)*6/(2*np.pi)
   panel(ds,skin,153+48*k,6,8,u,(.855-Z)*7/.75,(X*sign>0)&(Z<.855))
 write(group+kit,body,ds,np.ones(len(shell),bool),skin,tag)
u,v,h=x.T;U=np.abs(u)
arm=np.isin(bodyweights[:,0],[7,8,9,13,14,15])
neckline=1.409+.11*np.minimum(1,(U/.089)**2)+np.clip((v+.048)/.08,0,1)*.025
# Straps run across the shoulder and join the back panel.
neckline+=np.clip((U-.071)*3.7,0,.105)
outer=np.interp(h,[1.22,1.36,1.397,1.413,1.47,1.56],[.16,.19,.152,.123,.111,.107])
top=np.minimum.reduce([h-1.242,neckline-h,outer-U,np.where(arm&(h<1.441),-.01,.03)])
bottom=np.minimum.reduce([1.003-h,h-(.824+.067*np.clip((U-.034)/.12,0,1)),.174-U,np.where(arm,-.01,.03)])
# Shared body stays complete for both wardrobes. Use anatomical masks to
# keep the hands out of the hip panel even when the fingers brush it.
arms=np.isin(bodyweights[:,0],[7,8,9,13,14,15])
low=np.minimum.reduce([.997-h,h-(.823+.058*np.clip((U-.04)/.111,0,1)**1.7),.172-U,np.where(arms,-.04,.04)])
garment(np.minimum(top,neckline-h-.021*np.exp(-(U/.056)**2)),0,'Coton',4,.0016)
garment(low,1,'Coton',4,.0018)
#garment(np.minimum.reduce([h-1.227,neckline+.008-h,outer+.006-U,np.where(arm&(h<1.441),-.01,.03)]),0,'Jersey turquoise',8,.0026)
#garment(np.minimum.reduce([1.034-h,h-(.798+.012*np.clip((U-.058)/.1,0,1)),.176-U,np.where(arms,-.04,.04)]),1,'Sergé brun',8,.0042)
palette.update(Noel='f3f0ea',Flanelle='f4f0ea')
#garment(np.minimum.reduce([h-1.227,neckline+.008-h,outer+.006-U,np.where(arm&(h<1.441),-.01,.03)]),0,'Noel',12,.0026)
garment(np.minimum.reduce([1.024-h,h-.105,np.where(arms,-.05,.05),.181-U]),1,'Flanelle',12,.002)
# Independent pattern meshes from the authored wardrobe, fitted against the posed body.
from mathutils.bvhtree import BVHTree
def bodytree(d):return BVHTree.FromPolygons(d[0].tolist(),d[2].tolist(),all_triangles=True)
trees=[bodytree(d) for d in legs]
def fit(d,j,top=False):
 X,N,F,M=d
 X=X.copy()
 for i,p in enumerate(X):
  hit,nor,_,dist=trees[j].find_nearest(p)
  if hit is None or dist>.055:continue
  normal=np.array(nor)
  signed=(p-np.array(hit))@normal
  if signed<.004:X[i]+=normal*(.004-signed)
 return X,N,F,M
def normals(X,F):
 n=np.zeros_like(X);cross=np.cross(X[F[:,1]]-X[F[:,0]],X[F[:,2]]-X[F[:,0]])
 for k in range(3):np.add.at(n,F[:,k],cross)
 return n/np.maximum(1e-10,np.linalg.norm(n,axis=1)[:,None])
def shell(o,ds,kit,tag=None):
 X,N,F,M=ds[0]
 near=np.array([tree.find(p)[1] for p in X])
 W=bodyweights[near].copy()
 if o==short:W=weights(o,X) if tag!='Velours' else np.tile(np.array([0,0,0,0,255,0,0,0],'u1'),(len(X),1))
 if o==crop:
  # The shoulder seam is anchored to the thorax. Never borrow arm weights.
  W=weights(o,X)
  u=np.arctan2(X[:,0],-X[:,1]-.048)*12/(2*np.pi)
  panel(ds,W,117,12,3,u,(1.353-X[:,2])*2/.117,X[:,2]<1.353)
 if tag=='Velours':
  k=np.arange(len(X))
  panel(ds,W,45,12,6,(k%120)/10,(k//120)*5/28,k>=0)
 print('pattern',o.name,len(X),X.min(0),X.max(0),flush=True)
 write(kit+(len(ds)>1),o,ds,np.ones(len(F),bool),W,tag)
crop=b.data.objects['01 | Crop top']
shirt=fit(data(crop),0,True)
shell(crop,[shirt],8)
shell(crop,[shirt],12,'Noel')
# Transfer the local frame of the underlying thigh, including its rotation.
X0,_,F0,M0=pants[0]
near=np.array([[t[1] for t in tree.find_n(p,12)] for p in X0])
rest=ref[near]
wt=1/(.000035+np.sum((rest-X0[:,None])**2,axis=2))**1.6
wt/=wt.sum(1)[:,None]
def avg(A):return (A*wt[:,:,None]).sum(1)
origin=avg(rest)
tailored=[]
for j,d in enumerate(legs):
 now=d[0][near];center=avg(now)
 U0,_,VT=np.linalg.svd(np.einsum('kni,knj,kn->kij',now-center[:,None],rest-origin[:,None],wt))
 Q=U0@VT
 Q[np.linalg.det(Q)<0]=np.eye(3)
 X=center+np.einsum('kij,kj->ki',Q,X0-origin)
 X=fit((X,None,F0,M0),j)[0]
 tailored.append((X,normals(X,F0),F0,M0))
shell(short,tailored,8)
# Fourth outfit: plum ribbed bodice and a panelled, knife-pleated skirt.
palette.update(Prune='753657',Velours='302543')
shell(crop,[shirt],16,'Prune')
F=[];ds=[];cols=120;rows=29
for j in range(9):
 X=[];t=j/8
 for r in range(rows):
  a=r/(rows-1)
  for k in range(cols):
   theta=2*np.pi*k/cols
   pleat=.009*a*np.sin(theta*20)
   rx=.137+.071*a+.022*np.sin(a*np.pi)+pleat
   ry=.116+.046*a+pleat
   front=np.cos(theta)
   point=np.array([rx*np.sin(theta),-.006-ry*front,1.044-a*.384])
   bend=t*1.43
   ease=min(1,a*4)
   point[1]-=a*.36*np.sin(bend)
   point[2]+=a*.384*(1-np.cos(bend))
   point[2]+=ease*(ry-.057*a)*np.sign(front)*abs(front)**.32*np.sin(bend)
   point[1]+=ease*ry*front*(1-np.cos(bend))
   point[2]+=.035*t*max(0,front)*(1-ease)
   point[0]*=1-.065*t
   X.append(point)
   if not j and r:
    b0=r*cols+k;b1=r*cols+(k+1)%cols
    F.extend([[b0-cols,b0,b1],[b0-cols,b1,b1-cols]])
 X=np.array(X);facesSkirt=np.array(F)
 ds.append(fit((X,normals(X,facesSkirt),facesSkirt,np.zeros(len(F),int)),j))
shell(short,ds,16,'Velours')

# A pair of curved shells per eye rolls over the cornea. Each has a fine lash edge.
for side in [-1,1]:
 for upper in [True,False]:
  for lash in [False,True]:
   if lash and not upper:continue
   width=64;rows=1 if lash else 18
   V=[];N=[];F=[]
   for j in range(rows+1):
    for i in range(width+1):
     ang=(i/width-.5)*2.94;dx=np.sin(ang);d=np.cos(ang)
     a=(.465 if upper else -.39)+(.052*j-.02 if lash else (1 if upper else -1)*j/rows*1.16)
     r=1.065 if lash else 1.045
     V.append((side*.031+.01545*dx*r,-.129-.01382*d*np.cos(a)*r,1.69385+.01499*d*np.sin(a)*r))
     N.append((dx,-d*np.cos(a),d*np.sin(a)))
     k=len(V)-1
     if i and j:F.extend([[k-width-2,k-width-1,k],[k-width-2,k,k-1]])
   if not upper:F=[t[::-1] for t in F]
   W=np.tile(np.array([27 if upper else 28,0,0,0,255,0,0,0],'u1'),(len(V),1))
   write(0,body,[(np.array(V),np.array(N),np.array(F),np.zeros(len(F),int))],np.ones(len(F),bool),W,'Cils' if lash else 'Lid')
for d in legs+faces:d[3][:]=0
write(0,body,legs[:1],~(a0|c));write(1,body,legs,a0)
out.write(bytes([254]));out.close()
out=open('Lara15.face','wb');out.write(b'F15A')
write(2,body,faces,c)
# Tapered temple locks. The scalp roots stay fixed, while the tips
# are split into four independently lagged groups on either side.
rng=np.random.default_rng(151)
for side in (-1,1):
 X=[];N=[];F=[];W=[]
 for strand in range(112):
  layer=strand%3
  length=rng.uniform(.045,.143)
  phase=rng.uniform(0,6.28);dx=rng.normal(0,.0025);depth=rng.uniform(-.006,.006)
  for j in range(15):
   a=j/14;z=1.749-length*a
   x=side*(.063+dx+.009*np.sin(4*a+phase)*a+.009*np.sin(2.7*a))
   y=-.103+depth+.018*a+.006*np.sin(phase+5*a)*a
   width=(.00036 if strand<28 else .00019)*(1-.91*a)
   for k in range(3):
    ang=k*2*np.pi/3;u=np.cos(ang);v=np.sin(ang)
    X.append([x+u*width,y+v*width,z]);N.append([u,v,0])
    value=int(255*a*a)
    W.append([3,249+(0 if side<0 else 3)+layer,0,0,255-value,value,0,0])
   if j:
    for k in range(3):
     a0=len(X)-3+k;b0=len(X)-3+(k+1)%3
     F.extend([[a0-3,a0,b0],[a0-3,b0,b0-3]])
 write(0,body,[(np.array(X),np.array(N),np.array(F),np.zeros(len(F),int))],np.ones(len(F),bool),np.array(W,'u1'),'Châtain')
for start in [45,117,153,201]:
 pos,W=panels[start]
 print('grid',start,pos.shape,flush=True)
 aux.write(pos.tobytes());aux.write(W.tobytes())
out.write(b'\xff');out.close();aux.close()
