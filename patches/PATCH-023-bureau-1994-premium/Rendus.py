"""Product photography of the saved editable Blender master."""
from math import radians
from pathlib import Path
from tempfile import TemporaryDirectory
import bpy
import numpy as np
from mathutils import Vector
import Atelier
from Atelier import box, material, place

C14='CRT14_Office_Classic_Jauni'
C15='CRT15_Office_Standard_Creme'
C17='CRT17_Office_Executive_Ivoire'
K1='Keyboard_101_Mech_DIN_Use'
K2='Keyboard_101_Mech_PS2_Bicolore'
K3='Keyboard_Compact_PS2_Creme'
M1='Mouse_2Button_MSLike_Serie_Ivoire_Gris'
M2='Mouse_2Button_Angular_Serie_Beige'
M3='Mouse_3Button_PS2_Gris_Perle'
P1='Mousepad_Rect_Soft_Bleu'
P2='Mousepad_Square_Firm_Gris'
P3='Mousepad_Rect_Soft_Sylve'
P4='Mousepad_Square_Firm_Sylve'

OVERVIEW={
    C14:((-.59,.066,0),-11),C15:((-.02,.064,0),0),C17:((.61,.087,0),-18),
    K1:((-.635,-.358,0),-6),K3:((-.075,-.317,0),4),K2:((.53,-.324,0),10),
    P1:((-.544,-.63,0),-8),M1:((-.536,-.656,.0063),-8),
    P3:((-.015,-.59,0),2),M3:((-.018,-.617,.0063),-9),
    P2:((.56,-.587,0),12),M2:((.57,-.618,.0028),-5),
}


def point(obj,target):
    obj.rotation_euler=(Vector(target)-obj.location).to_track_quat('-Z','Y').to_euler()


def panel(name,location,energy,size,color,target):
    data=bpy.data.lights.new(name,'AREA')
    data.shape='DISK'
    data.energy=energy
    data.size=size
    data.color=color
    obj=place(bpy.data.objects.new(name,data),location=location)
    point(obj,target)
    return obj


def shot(scene,assets,eye,focus,scale):
    catalog=bpy.data.collections['BUREAU 1994 PREMIUM']
    for col in catalog.children:
        visible=col.name in assets
        col.hide_render=not visible
        for obj in col.objects:
            obj.hide_set(not visible)
        if not visible:
            continue
        position,angle,*rotation=assets[col.name]
        root=bpy.data.objects[col.name]
        root.location=position
        root.rotation_euler=(radians(rotation[0]),0,radians(angle)) if rotation else (0,0,radians(angle))
    camera=scene.camera
    camera.data.ortho_scale=scale
    camera.location=eye
    point(camera,focus)
    bpy.context.view_layer.update()


def stage(scene):
    studio=bpy.data.collections.new('PLATEAU PHOTO')
    scene.collection.children.link(studio)
    Atelier.COLLECTION=studio
    floor=material('Plateau gris graphite',(.078,.089,.090),.63,grain=.11)
    box('Table du plateau',(0,0,-.031),(200,200,.062),0,floor,None)
    camera=bpy.data.cameras.new('Appareil de prise de vue')
    camera.type='ORTHO'
    camera.clip_end=240
    scene.camera=place(bpy.data.objects.new('Appareil de prise de vue',camera))
    panel('Diffuseur principal',(-1.1,-1.3,2.3),405,1.5,(1,.875,.72),(0,0,.1))
    panel('Remplissage caméra',(1.15,-.70,1.4),145,1.33,(.75,.86,1),(0,0,.1))
    panel('Bande du haut',(.12,.73,1.91),330,1.12,(.94,.98,1),(0,0,.0))
    world=bpy.data.worlds.new('Ambiance du plateau')
    world.use_nodes=True
    world.node_tree.nodes.get('Background').inputs[0].default_value=(.34,.38,.44,1)
    world.node_tree.nodes.get('Background').inputs[1].default_value=.23
    scene.world=world
    scene.render.engine='CYCLES'
    scene.cycles.samples=28
    scene.cycles.use_denoising=False
    scene.cycles.max_bounces=6
    scene.view_settings.view_transform='AgX'
    scene.view_settings.look='AgX - Medium High Contrast'
    scene.view_settings.exposure=-.93
    scene.render.resolution_x=1920
    scene.render.resolution_y=1240
    shot(scene,OVERVIEW,(.36,-2.05,1.06),(0,-.16,.111),2.00)
    for screen in bpy.data.screens:
        for area in screen.areas:
            if area.type=='VIEW_3D':
                area.spaces.active.region_3d.view_perspective='CAMERA'
                area.spaces.active.overlay.show_overlays=False
    bpy.ops.object.select_all(action='DESELECT')


def take(scene,file,w,h,draft):
    scene.render.resolution_x=w
    scene.render.resolution_y=h
    scene.render.resolution_percentage=55 if draft else 100
    scene.cycles.use_denoising=False
    scene.cycles.use_adaptive_sampling=True
    scene.cycles.adaptive_threshold=.034 if draft else .018
    scene.cycles.samples=14 if draft else 64
    scene.render.image_settings.file_format='JPEG' if file.suffix=='.jpg' else 'PNG'
    scene.render.image_settings.quality=94
    scene.render.filepath=str(file)
    bpy.ops.render.render(write_still=True)


def compose(scene,panels,out):
    pixels=[]
    n=14
    for path in panels:
        image=bpy.data.images.load(str(path),check_existing=False)
        w,h=image.size[:]
        arr=np.empty(w*h*4,dtype=np.float32)
        image.pixels.foreach_get(arr)
        pixels.append(arr.reshape((h,w,4)))
        bpy.data.images.remove(image)
    combined=np.full((2*h+3*n,2*w+3*n,4),.11,dtype=np.float32)
    combined[:,:,3]=1
    for i,arr in enumerate(pixels):
        x=n+(i%2)*(w+n)
        y=n+(1-i//2)*(h+n)
        combined[y:y+h,x:x+w,:]=arr
    canvas=bpy.data.images.new('Planche des détails',width=combined.shape[1],height=combined.shape[0])
    canvas.pixels.foreach_set(combined.ravel())
    scene.render.image_settings.file_format='JPEG'
    scene.render.image_settings.quality=95
    scene.view_settings.view_transform='Standard'
    scene.view_settings.look='None'
    scene.view_settings.exposure=0
    canvas.save_render(filepath=str(out),scene=scene)


def render(out,draft):
    scene=bpy.context.scene
    take(scene,out/'Apercu.jpg',1950,1330,draft)
    views=[
        ({C14:((0,.014,0),-3)},(.30,-.76,.31),(0,-.16,.22),.465),
        ({C17:((0,0,0),0)},(.41,.86,.37),(-.06,.261,.18),.494),
        ({K1:((0,.003,0),4)},(.066,-.25,.51),(-.034,-.002,.027),.502),
        ({M1:((-.15,-.085,0),-3),M2:((-.097,.124,.0282),84,180),
           M3:((.025,-.073,.0029),-13),P4:((.032,-.037,0),-3)},
           (.095,-.33,.64),(-.014,.034,.019),.482),
    ]
    with TemporaryDirectory(prefix='oasis-bureau-rendus-') as temporary:
        saved=[]
        for i,(assets,eye,focus,scale) in enumerate(views):
            shot(scene,assets,eye,focus,scale)
            file=Path(temporary)/('studio-'+str(i)+'.png')
            take(scene,file,1020,760,draft)
            saved.append(file)
        compose(scene,saved,out/'Detail.jpg')
