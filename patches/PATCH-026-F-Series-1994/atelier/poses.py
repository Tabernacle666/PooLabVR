from core import *
from nose import curve
def pose():
    rotkey(root,1,Z,0);rotkey(root,181,Z,0)
    # Original root retained by importers that strip static hierarchies.
    for frame,amount in [(1,0),(13,0),(35,1),(67,1),(90,0),(181,0)]:
        for s,k in [(-1,'L'),(1,'R')]:
            rotkey(ALL['DOOR_'+k],frame,Z,s*rad(67)*amount)
    for step in range(49):
        frame=1+step*2
        a=min(max((frame-13)/22,0),1,max((89-frame)/22,0))
        for s,k in [(-1,'L'),(1,'R')]:
            rotkey(ALL['CRANK_'+k],frame,X,s*a*3*tau)
            g=ALL['GLASS_'+k]
            rotkey(g,frame,Y,s*.138*a)
            movkey(g,frame,(-s*9*a,0,-558*a))
    for name,v in fasteners.items():
        w=V(v['axis']);o=ALL[name]
        for j in range(97):
            # Resolve rotations below half a turn per key, then remove by hand.
            ratio=min(j/80,1.0)
            depth=v['travel']-3
            rotkey(o,36+j*.25,w,tau*(depth/v['pitch'])*ratio)
            movkey(o,36+j*.25,w*(depth*ratio+max(0,(j-80)/16)*18))
        rotkey(o,68,w,tau*depth/v['pitch']);movkey(o,68,w*(depth+18))
        for k in [1,35,69,181]:
            rotkey(o,k,w,0);movkey(o,k,O)
    for s,k in [(-1,'L'),(1,'R')]:
        base=ALL['DOOR_BASE_'+k]
        for frame,a in [(1,0),(63,0),(66,1),(68,1),(69,0),(181,0)]:
            movkey(base,frame,(s*a*252,0,64*a))
    for frame in range(91,158):
        f=min((frame-91)/19,1,(157-frame)/19)
        a=rad(62)*f
        rotkey(ALL['TILT_FRONT'],frame,X,-a)
        for s,k in [(-1,'L'),(1,'R')]:
            points=curve(a,s)
            for i,o in enumerate(stages[k]):
                A,B=points[i:i+2]
                tangent=(B-A).normalized()
                q=V(Z).rotation_difference(tangent)@Quaternion(Z,(i%2)*pi/2)
                if o.rotation_quaternion.dot(q)<0:q.negate()
                o.rotation_quaternion=q;o.location=(A+B)*.0005
                o.keyframe_insert('location',frame=frame);o.keyframe_insert('rotation_quaternion',frame=frame)
    for n,d in pivots.items():
        if d['role']=='gauge':
            for frame,f in [(1,d['default']),(155,d['default']),(170,1),(181,d['default'])]:
                a,b=d['degrees'];rotkey(ALL[n],frame,Y,rad(a+f*(b-a)))
    for f,t in [(1,0),(157,0),(163,1),(169,0),(175,-1),(181,0)]:
        for s,k in [(-1,'L'),(1,'R')]:
            rotkey(ALL['KNUCKLE_F'+k],f,Z,rad(-t*17))
            if heavy:rotkey(ALL['WALKING_BEAM_'+k],f,X,rad(s*t*3.5))
        for n in (['F','A','B'] if heavy else ['F','A']):
            rotkey(ALL['AXLE_'+n],f,Y,rad(t*(2.45 if n!='A' else -2.45)))
            movkey(ALL['AXLE_'+n],f,(0,0,t*16))
            for k in ['L','R']:rotkey(ALL['ROLL_'+n+k],f,X,-(f-157)*.21 if f>157 else 0)
        rotkey(ALL['STEERING'],f,pivots['STEERING']['axis'],-t*2.6)
        for n in ['BRAKE','THROTTLE']:rotkey(ALL[n],f,X,rad((max(0,t) if n=='BRAKE' else max(0,-t))*14))
    for a in bpy.data.actions:
        for fc in a.fcurves:
            for k in fc.keyframe_points:k.interpolation='LINEAR'
    for key,(c,rgb,level) in lamps.items():
        b=M[key].node_tree.nodes.get('Principled BSDF')
        inp=b.inputs['Emission Strength']
        for f,on in [(1,False),(75,False),(76,True),(85,True),(86,False),(181,False)]:
            inp.default_value=level if on and c in ['head','park','panel'] else (.19 if c=='panel' else 0)
            inp.keyframe_insert('default_value',frame=f)
    for f,n in [(1,'Repos'),(35,'Portes et vitres'),(67,'Dépose'),(80,'Feux'),(123,'Entretien'),(163,'Croisement'),(170,'Cadrans')]:S.timeline_markers.new(n,frame=f)
    S.frame_set(1);bpy.context.view_layer.update()
