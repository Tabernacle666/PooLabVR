"""Cycles. Les vues isolées et la coupe n'altèrent pas le fichier Blender."""
from pathlib import Path
import sys,bpy
d,width,samples,*views=sys.argv[sys.argv.index('--')+1:]
S=bpy.context.scene
S.render.engine='CYCLES'
S.cycles.use_denoising=False
S.cycles.samples=int(samples)
S.cycles.use_adaptive_sampling=True
S.cycles.adaptive_threshold=.048
S.cycles.adaptive_min_samples=6
S.cycles.sample_clamp_indirect=4
S.render.resolution_x=int(width);S.render.resolution_y=round(int(width)*.62)
S.render.image_settings.file_format='JPEG';S.render.image_settings.quality=94
fill=bpy.data.lights.new("Studio | rebond cabine","AREA");fill.shape="DISK";fill.size=.52;fill.energy=14
lamp=bpy.data.objects.new("Cab fill",fill);S.collection.objects.link(lamp);lamp.location=(.04,-1.275,2.02)
ob=bpy.data.objects
rig=next(o for o in ob if o.name.startswith('FORD_'))
parts=set(rig.children_recursive)
def assembly(key):
    return set(ob[key].children_recursive)
front=assembly('ROLL_FL')
dual=assembly('ROLL_AL')
positions={o:o.location.copy() for o in ob['ROLL_AL'].children}
bounce=bpy.data.lights.new("Studio bottom","AREA");bounce.shape="DISK";bounce.size=5;bounce.energy=720
soft=bpy.data.objects.new("Lower fill",bounce);S.collection.objects.link(soft);soft.rotation_euler[0]=3.14159265
for view in views:
    name,_,frame=view.partition('@')
    S.frame_set(int(frame or 1))
    S.camera=ob[name]
    lamp.hide_render=name not in ("Poste","Compteurs","Porte")
    below=name in ('Dessous','Ponts','TrainAvant')
    soft.hide_render=not below;soft.location=(0,S.camera.location.y,-2)
    isolate=front if name in ('ProfilRoue','ArriereRoue','Flanc','Pneu') else dual if name in ('Coupe','Eclate') else None
    ob['Cyc'].hide_render=below or isolate is not None
    for obj in parts:
        if obj.type in ('MESH','FONT'):obj.hide_render=isolate is not None and obj not in isolate
    for o,p in positions.items():
        o.location=p
        if name=='Eclate':
            delta=0
            if o.name.startswith('Budd outer'):delta=1.92
            if o.name=='RIM_ALO':delta=1.37
            if o.name.startswith('Budd inner'):delta=.96
            if o.name=='RIM_ALI':delta=.55
            o.location.x-=delta
    S.render.filepath=str(Path(d).resolve()/(Path(bpy.data.filepath).stem+'-'+view+'.jpg'))
    bpy.ops.render.render(write_still=True)
