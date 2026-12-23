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
  o.data.bevel_resolution=0
  o.data.resolution_u=2
  if 'Mèches' in o.name:
   for i,sp in enumerate(list(o.data.splines)):
    if i%4:o.data.splines.remove(sp)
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
out=open('Lara09.bin','wb');out.write(b'L09A')
def write(group,o,D,mask):
 x,n,f,mi=D[0]
 for i in np.unique(mi[mask]):
  ids,idx=np.unique(f[mask&(mi==i)],return_inverse=True)
  name=o.data.materials[i].name
  out.write(struct.pack('<B3sBII',group,bytes.fromhex(palette[name]),int(name=='Laiton'),len(ids),idx.size))
  assert len(ids)<65536,(o.name,len(ids))
  out.write(idx.astype('<u2').tobytes())
  for xx,nn,ff,_ in D:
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
full(1,short,pants)
sit(0)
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
out.write(b'\xff');out.close()
