"""Export GLB 2.0 de l'assemblage Blender évalué, instances et pivots conservés."""
import struct
from core import *
import wheels

def vector(data,prop,n,dtype=np.float32):
    values=np.empty(len(data)*n,dtype)
    data.foreach_get(prop,values)
    return values.reshape(-1,n)

def xyz(v):return [v[0],v[2],-v[1]]
def xyzw(q):return xyz(q[1:])+[q[0]]
def dump(x):return json.dumps(x,separators=(',',':'),ensure_ascii=False,allow_nan=False).encode()
def export(report):
    S.frame_set(1)
    bpy.context.view_layer.update()
    graph=bpy.context.evaluated_depsgraph_get()
    objects=[root]+sorted(root.children_recursive,key=lambda o:o.name)
    ids={o:i for i,o in enumerate(objects)}
    meshes=[];nodes=[];materials=[];views=[];acc=[]
    binary=bytearray()
    def add(arr,kind='VEC3',limits=False,target=None):
        a=np.ascontiguousarray(arr)
        if not np.isfinite(a).all():raise ValueError(kind)
        view=dict(buffer=0,byteOffset=len(binary),byteLength=a.nbytes)
        if target:view['target']=target
        views.append(view)
        binary.extend(a.tobytes());binary.extend(bytes((-len(binary))%4))
        item=dict(bufferView=len(views)-1,componentType={'f':5126,'H':5123,'I':5125}[a.dtype.char],count=len(a),type=kind)
        if limits:
            v=a.reshape(len(a),-1)
            item.update(min=v.min(axis=0).tolist(),max=v.max(axis=0).tolist())
        acc.append(item)
        return len(acc)-1
    bymat={};bydata={};tris=[];usage=[]
    def mesh(o):
        key=(o.data,o if len(o.modifiers) else None)
        if key in bydata:
            idx=bydata[key];usage[idx]+=1;return idx
        obj=o.evaluated_get(graph)
        me=obj.to_mesh()
        try:
            mat=o.data.materials[0].name
            v=vector(me.vertices,'co',3)
            idx=vector(me.loop_triangles,'loops',3,np.int32).reshape(-1)
            if not len(idx):raise ValueError(o.name+' has no surface')
            vi=vector(me.loops,'vertex_index',1,np.int32).reshape(-1)
            if me.normals_domain=='POINT':
                n=vector(me.vertices,'normal',3)
                idx=vi[idx]
            else:
                n=vector(me.corner_normals,'vector',3)
                # Preserve hard edges and smooth splits without exploding triangle corners.
                tag=np.column_stack([vi,np.rint(n*1e5).astype(np.int32)])
                _,src,rev=np.unique(tag.view('V16').ravel(),return_index=True,return_inverse=True)
                v=v[vi[src]];n=n[src];idx=rev.ravel()[idx]
            lengths=np.linalg.norm(n,axis=1)
            n[lengths<.001]=[0,0,1]
            n/=np.linalg.norm(n,axis=1)[:,None]
            v=v[:,[0,2,1]];v[:,2]*=-1
            n=n[:,[0,2,1]];n[:,2]*=-1
            if mat not in bymat:
                bymat[mat]=len(materials)
                material=dict(name=mat,pbrMetallicRoughness=P[mat],doubleSided=True)
                if mat in lamps:material['extras']=dict(circuit=lamps[mat][0],emissionRGB=list(linear(lamps[mat][1])),gain=lamps[mat][2])
                if P[mat]['baseColorFactor'][3]<1:material['alphaMode']='BLEND'
                materials.append(material)
            attr=dict(POSITION=add(v,limits=True,target=34962),NORMAL=add(n,target=34962))
            ii=add(idx.astype('H' if len(v)<65535 else 'I'),'SCALAR',target=34963)
            prim=dict(attributes=attr,indices=ii,material=bymat[mat])
            bydata[key]=len(meshes);tris.append(len(idx)//3);usage.append(1)
            meshes.append(dict(name=o.data.name,primitives=[prim]))
            return bydata[key]
        finally:obj.to_mesh_clear()
    anim=dict(name='Atelier_30fps',channels=[],samplers=[])
    timekeys={}
    for o in objects:
        node=dict(name=o.name,translation=xyz(o.location),rotation=xyzw(o.rotation_quaternion.normalized()),scale=[o.scale.x,o.scale.z,o.scale.y])
        if o.type!='EMPTY':node['mesh']=mesh(o)
        if o.name in pivots:node['extras']=dict(role=pivots[o.name]['role'],**anchors.get(o.name,{}))
        nodes.append(node)
        if not o.animation_data or not o.animation_data.action:continue
        for key,path in [('location','translation'),('rotation_quaternion','rotation')]:
            fc=sorted([f for f in o.animation_data.action.fcurves if f.data_path==key],key=lambda f:f.array_index)
            if not fc:continue
            frames=tuple(sorted({float(k.co[0]) for f in fc for k in f.keyframe_points}))
            if frames not in timekeys:
                timekeys[frames]=add((np.asarray(frames,dtype='f')-1)/30,'SCALAR',True)
            values=[[f.evaluate(t) for f in fc] for t in frames]
            if path=='rotation':
                values=np.array([xyzw(q) for q in values],dtype='f')
                values/=np.linalg.norm(values,axis=1)[:,None]
                for j in range(1,len(values)):
                    if values[j]@values[j-1]<0:values[j]*=-1
            else:values=np.array([xyz(v) for v in values],dtype='f')
            stream=add(values,'VEC4' if path=='rotation' else 'VEC3')
            anim['channels'].append(dict(sampler=len(anim['samplers']),target=dict(node=ids[o],path=path)))
            anim['samplers'].append(dict(input=timekeys[frames],output=stream,interpolation='LINEAR'))
    for o in objects[1:]:nodes[ids[o.parent]].setdefault('children',[]).append(ids[o])
    stats=dict(nodes=len(nodes),instances=sum(usage),meshes=len(meshes),triangles=sum(a*b for a,b in zip(tris,usage)),distinctTriangles=sum(tris),channels=len(anim['channels']),materials=len(materials))
    print(stats,flush=True)
    if not draft:assert stats['triangles']>12000000
    doc=dict(asset=dict(version='2.0',generator='OASIS / Blender '+bpy.app.version_string),scene=0,scenes=[dict(nodes=[0])],nodes=nodes,meshes=meshes,accessors=acc,materials=materials,bufferViews=views,buffers=[dict(byteLength=len(binary))],animations=[anim])
    js=dump(doc);js+=b' '*(-len(js)%4)
    with (OUT/(variant+'.glb')).open('wb') as g:
        g.write(struct.pack('<4sIII4s',b'glTF',2,28+len(js)+len(binary),len(js),b'JSON'))
        g.write(js);g.write(struct.pack('<I4s',len(binary),b'BIN\0'));g.write(binary)
    metadata=dict(id=variant,root=root.name,stats=stats,checks=report,
        axes='Authoring mm X right Y forward Z up. GLB m X right Y up Z back.',
        wheelbase_mm=WB,behind_axle_mm=AF,rear_axle_y_mm=axles,tyre_radius_mm=radius,section_mm=wheels.width,dual_pitch_mm=wheels.offset*2,
        authoring=pivots,sockets=anchors,fasteners=fasteners,lamps={k:v for k,v in lamps.items() if k in bymat},
        nodeIndex={o.name:ids[o] for o in objects if o.type=='EMPTY' or o.name.startswith('CHECK_')},
        animation=dict(fps=30,door=[13,35],glass=[13,35],unscrew=[36,60],liftOff=[63,66],tilt=[91,110],tiltDegrees=62,linksPerSide=32))
    (OUT/(variant+'-rig.json')).write_text(json.dumps(metadata,ensure_ascii=False,indent=2,allow_nan=False)+'\n',encoding='utf8')
