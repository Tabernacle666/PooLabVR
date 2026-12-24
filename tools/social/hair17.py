import bpy,numpy as np
from mathutils import Vector
sc=bpy.context.scene;sc.frame_set(1)
paths=[]
for o in sc.objects:
 if not o.name.startswith('Mèches '):continue
 for sp in o.data.splines:
  paths.append([list(o.matrix_world@Vector(p.co[:3])) for p in sp.points])
P=np.array([np.stack([np.interp(np.linspace(0,len(a)-1,38),np.arange(len(a)),col) for col in np.array(a).T],1) for a in paths if len(a)>10])[:,:,[0,2,1]]*[-1,1,1]
print(P.shape,P.min((0,1)),P.max((0,1)),P[4,::10],flush=True)
np.save('guides.npy',P)
