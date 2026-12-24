# blender -b art/social/Lara-Marche09.blend -P tools/social/tips.py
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

sit(0);b.context.view_layer.update()
import json
def point(p):
 x,y,z=R.matrix_world@p
 return [-x,z,y]
d={n.name:[point(n.head),point(n.tail)] for n in P if 'finger' in n.name or 'toe' in n.name or 'thumb' in n.name}
print(list(d)[:20]);json.dump(d,open('tips.json','w'))
