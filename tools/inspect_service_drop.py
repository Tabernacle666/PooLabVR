"""blender -b -t 4 --python-exit-code 1 -P tools/inspect_service_drop.py -- pilot.txt
The text file is the geometry emitted by test_service_drops, in Blender axes.
"""
import sys
from pathlib import Path
from math import atan2
sys.path.insert(0,str(Path(__file__).resolve().parent))
from urban1994 import bpy, scene, ROOT, OUT, Vector, begin, box, rod, zinc, rubber, material

def asset(name,location,angle=0):
    bpy.ops.import_scene.gltf(filepath=str(OUT/(name+'.glb')))
    for obj in bpy.context.selected_objects:
        if not obj.parent:
            obj.location=location
            obj.rotation_euler.z=angle

begin('Bureau • test 2001')
panels=material('Allège',(.44,.42,.39),'metal.steel_painted')
glass=material('Vitrage',(.081,.139,.177),'metal.steel_painted',.36,.19)
ground=material('Sol',(.19,.205,.18),'metal.steel_painted')
road=material('Chaussée',(.085,.077,.076),'metal.steel_painted')
box('Sol',ground,(0,80,-.11),(160,110,.2))
box('Rue',road,(0,80,-.05),(8,110,.1))
for sign in (-1,1): box('Trottoir',panels,(sign*4.825,80,.07),(1.65,110,.15))
for line in Path(sys.argv[-1]).read_text().splitlines():
    key,*numbers=line.split()
    v=list(map(float,numbers))
    if key=='pole':
        foot=Vector(v)
        asset('hq-bois',foot)
        asset('hq-portee',foot-Vector((0,20.1168,0)))
        for i in range(7):
            asset('hq-portee',foot+Vector((0,(i+.5)*40.2336,0)))
            asset('hq-bois',foot+Vector((0,(i+1)*40.2336,0)))
    if key=='wall':
        angle=atan2(v[3],-v[4])
        asset('abonne-1991' if v[6] else 'abonne-1978',v[:3],angle)
    if key=='head':asset('tete-mat',v,angle)
    if key=='rod':rod('Liaison',zinc if v[1] else rubber,v[2:5],v[5:],v[0],12)
    if key=='box':
        a,b=Vector(v[1:4]),Vector(v[4:])
        box('Façade',glass if v[0] else panels,(a+b)/2,[abs(k) for k in a-b])
scene.render.engine='CYCLES'
scene.cycles.samples=16
scene.cycles.filter_width=.8
scene.cycles.use_denoising=False
scene.world=bpy.data.worlds.new('Ciel')
scene.world.color=(.66,.77,.88)
sun=bpy.data.lights.new('Soleil','SUN')
sun.energy=2.55
ob=bpy.data.objects.new('Jour',sun)
scene.collection.objects.link(ob)
ob.rotation_euler=(.68,-.51,-.19)
cam=bpy.data.objects.new('Portée',bpy.data.cameras.new('Portée'))
scene.collection.objects.link(cam)
scene.camera=cam
cam.location=(8,29,2.0)
cam.rotation_euler=(Vector((6,64,5.55))-cam.location).to_track_quat('-Z','Y').to_euler()
cam.data.lens=37
scene.render.resolution_x=2304
scene.render.resolution_y=1024
scene.render.resolution_percentage=100
scene.render.filepath=str(ROOT/'patches/Bureau-2001.png')
bpy.ops.render.render(write_still=True)
