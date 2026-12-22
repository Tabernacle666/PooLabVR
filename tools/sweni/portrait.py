import bpy, mathutils as mu, numpy as np,sys,os
bpy.ops.wm.read_factory_settings(use_empty=True)
s=bpy.context.scene
s.render.engine='CYCLES';s.cycles.samples=int(os.getenv('SAMPLES',30));s.cycles.use_denoising=False
s.cycles.max_bounces=3
s.render.resolution_x=int(os.getenv('RES',1680));s.render.resolution_y=int(s.render.resolution_x*.625);s.render.resolution_percentage=100
s.world=bpy.data.worlds.new('light');s.world.color=(.44,.516,.63)
s.view_settings.view_transform='AgX'; s.view_settings.look='AgX - Medium High Contrast'
def material(c):
 m=bpy.data.materials.new(str(c))
 v=[((c>>i&255)/255.)**2.2 for i in [16,8,0]]
 m.diffuse_color=(*v,1)
 m.roughness=.88
 return m
bpy.ops.mesh.primitive_plane_add(size=200)
bpy.context.object.data.materials.append(material(0xa18c71))
bpy.ops.object.light_add(type='SUN',location=(4,-3,6))
sun=bpy.context.object;sun.rotation_euler=(.56,.84,.03);sun.data.energy=4.26;sun.data.angle=.24
bpy.ops.object.light_add(type='SUN',location=(-3,6,5))
rim=bpy.context.object;rim.rotation_euler=(-.86,-.96,.19);rim.data.energy=3.85;rim.data.angle=.325;rim.data.color=(1.,.746,.474)
bpy.ops.object.camera_add(location=(3,-8,2.2))
s.camera=bpy.context.object
s.camera.data.lens=64
coat=material(0xaa8866);coat.use_nodes=True;tree=coat.node_tree;att=tree.nodes.new("ShaderNodeVertexColor");att.layer_name="Tint";bsdf=tree.nodes.get("Principled BSDF");tree.links.new(att.outputs[0],bsdf.inputs[0]);bsdf.inputs["Roughness"].default_value=.83
def specimen(i):
 a=np.fromfile('spec'+i+'.raw','f').reshape((-1,7));mesh=bpy.data.meshes.new('creature')
 mesh.from_pydata(a[:,[0,2,1]].tolist(),[],np.arange(len(a)).reshape(-1,3)[:,::-1].tolist());mesh.update()
 mesh.materials.append(coat);cs=a[:,6].astype(np.uint32);colors=np.ones((len(a),4),dtype="f");colors[:,:3]=(((cs[:,None]>>np.array([16,8,0]))&255)/255.)**2.2;mesh.color_attributes.new(name="Tint",type="FLOAT_COLOR",domain="POINT").data.foreach_set("color",colors.ravel())
 mesh.polygons.foreach_set('use_smooth',np.ones(len(a)//3,dtype='?'))
 mesh.normals_split_custom_set_from_vertices(a[:,[3,5,4]].tolist())
 ob=bpy.data.objects.new(i,mesh);s.collection.objects.link(ob)
 return ob
def draw(name,at,eye):
 s.camera.location=eye;s.camera.rotation_euler=(mu.Vector(at)-s.camera.location).to_track_quat('-Z','Y').to_euler()
 s.render.image_settings.file_format="JPEG";s.render.image_settings.quality=96
 s.render.filepath=os.path.abspath(name+'.jpg')
 bpy.ops.render.render(write_still=True)
def show(n,l,at,w,a,p=.12):
 if n not in sys.argv and 'all' not in sys.argv:return
 things=[]
 for i,x,z,y,r,size in l:
  ob=specimen(i);ob.location=(x,z,y);ob.rotation_euler.z=r;ob.scale=(size,)*3
  things.append(ob)
 target=np.array(at);pos=target+np.array([np.sin(a),-np.cos(a),p])*w*1.8
 draw('Sweni-'+n,target,pos)
 for ob in things:
  data=ob.data;bpy.data.objects.remove(ob,do_unlink=True);bpy.data.meshes.remove(data)
show('Lion',[('13',0,0,0,0,1)],(.754,0,.871),1.387,.71,.047)
show('Felins',[('11',-1.028,-.613,0,-.39,1.14),('03',1.151,.56,0,.31,.98)],(-.033,0,.564),5.3,.31,.155)
show('Elephants',[('20',-2.95,.27,0,-.38,1.03),('22',.24,-1.67,0,.13,.467),('23',2.3,.35,0,.24,.95)],(.748,0,1.424),10.88,.79,.15)
show('Rhinoceros',[('33',0,0,0,0,1)],(.39,0,.895),4.39,.598,.117)
show('Hippopotames',[('43',0,0,0,0,1)],(.427,0,.789),4.35,.533,.125)
show('Lionne',[('03',0,0,0,0,1)],(.03,0,.576),2.9,.437,.083)
show('raccord',[('20',0,0,0,0,1)],(1.959,0.,2.1),2.13,.25,.025)
show('boire',[('21',0,0,0,0,1)],(2.19,0.,1.61),2.63,.195,-.076)
show('narines',[('43',0,0,0,0,1)],(1.59,0.,.964),1.856,.63,.121)
show('trompe',[('22',0,0,0,0,1)],(1.98,0.,2.25),2.31,.71,.21)
show('eau',[('44',0,0,-1.522,0,1)],(1.523,0,.08),1.62,.18,.099)
show('profil',[('00',0,0,0,0,1)],(.026,0,.562),2.93,3.141,.042)
show('veille',[('03',0,0,0,0,1)],(.876,0,.891),1.04,.58,.123)
show('rhino',[('31',0,0,0,0,1)],(.362,0,.796),4.30,3.18,.079)
