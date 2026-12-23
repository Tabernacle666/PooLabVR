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
    if i%2:o.data.splines.remove(sp)
    else:sp.resolution_u=1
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
out=open('Lara10.bin','wb');out.write(b'L09A')
# Per-part bindings are shared by every pose and viseme.
import math
aux=open('Lara10.rig','wb')
aux.write(b'R10A')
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
 w=np.zeros((len(x),25),'f')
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
 if o.name.startswith('Tresse'):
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
 ids=np.argsort(-w,axis=1)[:,:4];v=np.take_along_axis(w,ids,1)
 return np.column_stack((ids,np.rint(255*v/v.sum(1)[:,None]))).astype('u1')

ref=data(body)[0];tree=KDTree(len(ref))
for i,pt in enumerate(ref):tree.insert(pt,i)
tree.balance();bodyweights=weights(body,ref)
def write(group,o,D,mask):
 x,n,f,mi=D[0]
 w=weights(o,x)
 for i in np.unique(mi[mask]):
  ids,idx=np.unique(f[mask&(mi==i)],return_inverse=True)
  name=o.data.materials[i].name
  aux.write(struct.pack("<I",len(ids)));aux.write(w[ids].tobytes())
  out.write(struct.pack('<B3sBII',group,bytes.fromhex(palette[name]),int(name=='Laiton'),len(ids),idx.size))
  assert len(ids)<65536,(o.name,len(ids))
  out.write(idx.astype('<u2').tobytes())
  for j,(xx,nn,ff,_) in enumerate(D):
   if o.name.startswith(('01 |','02 |')):
    # Move both shell layers in the same direction, reserving the largest folds for loose edges.
    X,Y,Z=xx.T
    if o==short:
     fold=.0026*np.exp(-((Z-.94)/.063)**2)*(.4+.6*j/8)*(1+np.sin(293*Z+41*np.abs(X)+12*Y))
    else:
     fold=.0018*np.exp(-((Z-1.22)/.068)**2)*(1+np.sin(347*Z-53*np.abs(X)+25*Y))
    radial=np.column_stack((X,Y,np.zeros(len(X))))
    xx=xx+radial*fold[:,None]/np.maximum(.035,np.linalg.norm(radial,axis=1)[:,None])
    tn=np.cross(xx[f[:,1]]-xx[f[:,0]],xx[f[:,2]]-xx[f[:,0]])
    nn=np.zeros_like(xx)
    for ci in range(3):np.add.at(nn,f[:,ci],tn)
    nn/=np.maximum(1e-9,np.linalg.norm(nn,axis=1)[:,None])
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
 D=data(o)
 if g==3 and o.name=='Semelle':print('sole',D[0].min(0))
 full(g,o,[D])
legs=[];pants=[]
for j in range(9):
 sit(j/8);legs.append(data(body));pants.append(data(short))
 print('seat',j,pants[-1][0].min(0),pants[-1][0].max(0),flush=True)
sit(0)
full(1,short,pants)
faces=[];teeth=[];tongue=[]
keys=body.data.shape_keys.key_blocks
for j,angle in enumerate([0,.22,.115,.045,.142,.045,.087,0,.045,.12,.028,.05]):
 for i,k in enumerate(keys):k.value=float(i==j and j!=0)
 rotate('jaw',Quaternion((1,0,0),angle));rotate('tongue03',Quaternion((1,0,0),-.35 if j==9 else 0))
 faces.append(data(body));teeth.append(data(b.data.objects['MakeHuman | Dents']));tongue.append(data(b.data.objects['MakeHuman | Langue']))
for o,D in [(b.data.objects['MakeHuman | Dents'],teeth),(b.data.objects['MakeHuman | Langue'],tongue)]:full(2,o,D)
x,n,f,_=legs[0]
def changed(D):return np.any(np.max([np.linalg.norm(d[0]-x,axis=1) for d in D],axis=0)[f]>1e-6,axis=1)
a=changed(legs);c=changed(faces);print(len(f),sum(a),sum(c),sum(a&c));assert not (a&c).any()
write(0,body,legs[:1],~(a|c));write(1,body,legs,a);write(2,body,faces,c)
out.write(b'\xff');out.close();aux.close()
