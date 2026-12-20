"""blender -b -t 4 --python-exit-code 1 -P tools/branchements1994.py
Origin on the wall at grade. -Y faces the street. Metres.
"""
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from urban1994 import (bpy,scene,ROOT,begin,box,rod,pipe,lathe,export,material,
                       zinc,alu,rubber,iron,paint,copper,Vector,cos,sin,tau,json,sources)

cream=material('Cadran email',(.79,.745,.595),'metal.steel_painted',.06,.32)
slate=material('Coffret ardoise',(.20,.23,.25),'metal.steel_painted',.18,.52)
ivory=material('Capot ivoire',(.61,.53,.41),'polymer.abs_matte')
grey=material('DIR gris',(.32,.32,.29),'polymer.abs_matte')
chrome=material('Bague polie',(.62,.66,.68),'metal.chrome',.90,.20)
red=material('Scelle rouge',(.5,.035,.012),'polymer.abs_matte')
lens=material('Liseret verre',(.38,.55,.59),'ceramic.porcelain_glazed',.19,.10)

def disk(name,m,x,y,h,r,d,n=32):
    rod(name,m,(x,-y,h),(x,-y-d,h),r,n)

def ring(name,m,x,y,h,r,t,n=64):
    pipe(name,m,[(x+r*cos(tau*j/n),-y,h+r*sin(tau*j/n)) for j in range(n+1)],t,8)

def label(value,x,y,h,size,m=rubber):
    font=bpy.data.curves.new('Typographie','FONT')
    font.body=value
    font.align_x='CENTER'
    font.align_y='CENTER'
    font.size=size
    font.resolution_u=3
    font.extrude=.00018
    ob=bpy.data.objects.new(value,font)
    import urban1994
    urban1994.coll.objects.link(ob)
    ob.location=(x,-y,h)
    ob.rotation_euler.x=tau/4
    ob.data.materials.append(m)
    bpy.ops.object.select_all(action='DESELECT')
    ob.select_set(True)
    bpy.context.view_layer.objects.active=ob
    bpy.ops.object.convert(target='MESH')
    bpy.ops.object.transform_apply(location=True,rotation=True,scale=True)

def screw(x,y,h):
    disk('Vis fendue',chrome,x,y,h,.004,.003,12)
    box('Fente',iron,(x,-y-.003,h),(.005,.0005,.0008))

def cabinet(x,h,w,d,t,m):
    box('Socle',iron,(x,-d*.39,h),(w,d*.79,t))
    box('Couvercle',m,(x,-d*.9,h),(w+.003,d*.22,t+.003))
    box('Pare-pluie',m,(x,-d*.57,h+t*.5),(w+.009,d*1.14,.009))
    for s in (-1,1):screw(x+s*(w*.5-.015),d*1.01,h-t*.5+.018)

def meter(late):
    x,h=-.166,1.54
    cabinet(x,h,.28,.134,.36 if late else .41,paint if late else slate)
    lathe('Sortie',zinc,x,-.073,[(.40,.028),(1.38,.028)])
    pipe('Entrée murale',zinc,[(x,-.073,.46),(x,-.073,.39),(x,-.05,.358),(x,.002,.358)],.028)
    for z in (.56,1.23,1.78):
        box('Bride',alu,(x,-.043,z),(.115,.086,.018))
        for s in (-1,1):screw(x+s*.045,.086,z)
    lathe('Presse-étoupe',zinc,x,-.073,[(1.68,.04),(1.75,.04),(1.76,.033),(1.82,.033)],12,False)
    disk('Assise',rubber,x,.134,h,.105,.030,64)
    disk('Bague',chrome,x,.154,h,.101,.019,64)
    disk('Boîtier',slate,x,.173,h,.094,.061,64)
    disk('Registre',cream,x,.234,h,.089,.006,64)
    ring('Jonc',chrome,x,.238,h,.092,.0035)
    ring('Bord du globe',lens,x,.244,h,.088,.003)
    # Opaque renderer: leave the dial aperture open, highlight only the glass rim.
    for j in range(5):
        dx=x+(j-2)*.031
        dz=h+.011
        sign=1 if j%2==0 else -1
        ring('Compteur décimal',iron,dx,.241,dz,.015,.00055,32)
        for k in range(10):
            a=k*tau/10*sign
            label(str(k),dx+.011*sin(a),.242,dz+.011*cos(a),.0066)
        a=(6.17,1.77,7.79,7.93,9.32)[j]*tau/10*sign
        rod('Aiguille',rubber,(dx,-.244,dz),(dx+.012*sin(a),-.244,dz+.012*cos(a)),.00086,6)
        disk('Pivot',iron,dx,.244,dz,.002,.001,10)
    label('KILOWATTHEURES',x,.241,h+.044,.009)
    label('240 V     60 Hz     3 FILS',x,.241,h-.017,.0075)
    box('Fenêtre du disque',rubber,(x,-.242,h-.034),(.119,.004,.014))
    box('Disque induction',alu,(x,-.245,h-.034),(.107,.003,.004))
    box('Index',red,(x+.019,-.247,h-.034),(.009,.001,.004))
    label('91  408281' if late else '78  271296',x,.241,h-.058,.012)
    for sign in (-1,1):screw(x+sign*.06,.24,h+.041)
    pipe('Fil du scellé',copper,[(x+.098,-.16,h),(x+.116,-.16,h-.013),(x+.113,-.16,h-.061)],.0013)
    box('Plomb',red,(x+.113,-.16,h-.061),(.016,.012,.02))

def telecom(late):
    x=.062
    cabinet(x,1.42,.135,.085,.211,ivory if late else slate)
    label('CATV',x,.087,1.45,.029,iron if late else cream)
    for i in range(3):
        lathe('Connecteur F',chrome,x+.029*(i-1),-.048,[(1.289,.007),(1.30,.009),(1.32,.009)],6,False)
    ring('Réserve coax',rubber,x,.047,1.183,.078,.0048)
    pipe('Coax',rubber,[(x,-.048,1.30),(x,-.048,1.254),(x+.032,-.048,1.254)],.0048)
    pipe('Retour',rubber,[(x-.029,-.048,1.30),(x-.029,-.048,1.272),(x-.029,.002,1.245)],.0048)
    box('Attache',zinc,(x,-.033,1.106),(.017,.066,.014))
    x=.232
    cabinet(x,1.454,.153,.092,.234 if late else .273,grey if late else ivory)
    for j in (-1,1):
        lathe('Charnière',zinc,x-.077,-.077,[(1.434+j*.073,.007),(1.474+j*.073,.007)])
        lathe('Passe-fil',rubber,x+.034*j,-.046,[(1.298,.012),(1.34,.012)])
    label('TELEPHONE',x,.094,1.508,.018)
    # Eight-position protected service jack behind the removable customer cover.
    box('Embase RJ33X',iron,(x,-.095,1.45),(.036,.01,.026))
    for j in range(8):box('Contact',copper,(x+(j-3.5)*.003,-.101,1.45),(.001,.003,.012))
    box('Volet abonné',grey if late else ivory,(x,-.106,1.45),(.103,.01,.066))
    screw(x+.04,.111,1.45)
    pipe('Paire cuivre',rubber,[(x-.034,-.046,1.31),(x-.034,-.046,1.247),(x,-.046,1.21),(x,.003,1.21)],.0036)

for i,year in enumerate(('1978','1991')):
    begin('Branchement '+year)
    meter(i)
    telecom(i)
    export('abonne-'+year,(i*.85,0,0))
begin('Tête de mât')
lathe('Collet',zinc,0,0,[(-.06,.042),(.078,.042),(.09,.055),(.13,.055),(.162,.02)])
pipe('Capuchon',alu,[(0,0,.12),(0,-.076,.12),(0,-.102,.085)],.041)
rod('Ancrage',zinc,(0,0,0),(0,-.153,0),.018)
disk('Isolateur',rubber,0,.124,0,.038,.052)
for i in (-1,1):
    pipe('Boucle égouttement',rubber,[(i*.014,-.102,.082),(i*.026,-.112,-.083),
         (i*.042,-.14,-.148),(i*.046,-.188,-.144),(i*.025,-.207,-.067),(0,-.154,0)],.009)
export('tete-mat',(-.166,-.073,2.25))
for i,m in enumerate((rubber,zinc)):
    begin('Profil '+m.name)
    lathe('Segment',m,0,0,[(-.5,1),(.5,1)],12)
    export(('fil','conduit')[i],(5+i*2.5,0,1.5))
    bpy.context.scene.collection.children[-1].hide_render=True
    bpy.context.scene.collection.children[-1].hide_viewport=True
# Short samples of the procedural risers, for the workbench only.
ob=bpy.data.objects.new('Deuxième tête',None)
ob.instance_type='COLLECTION'
ob.instance_collection=scene.collection.children[2]
ob.location=(.85,0,0)
scene.collection.objects.link(ob)
begin('Montage de démonstration')
for x in (0.,.85):
    rod('Tube galvanisé',zinc,(x-.166,-.073,1.79),(x-.166,-.073,2.25),.028)
    for a,y,h,r in [(.062,-.048,1.52,.005),(.232,-.046,1.56,.0037)]:
        rod('Descente',rubber,(x+a,y,h),(x+a,y,2.24),r)
box('Fond',paint,(.425,.035,1.2),(1.74,.07,2.4))
scene.world=bpy.data.worlds.new('Ciel')
scene.world.color=(.65,.7,.81)
scene.render.engine='CYCLES'
scene.cycles.samples=6
scene.cycles.use_denoising=False
def aim(ob,target):ob.rotation_euler=(Vector(target)-ob.location).to_track_quat('-Z','Y').to_euler()
for i,pos in enumerate([(-1,-1.6,3),(1.4,-.8,2.15)]):
    lamp=bpy.data.lights.new('Atelier','AREA')
    lamp.energy=54
    lamp.shape='DISK'
    lamp.size=1.12
    ob=bpy.data.objects.new('Softbox',lamp)
    scene.collection.objects.link(ob)
    ob.location=pos
    aim(ob,(.3,0,1.5))
cam=bpy.data.objects.new('Abonnés',bpy.data.cameras.new('Abonnés'))
scene.collection.objects.link(cam)
scene.camera=cam
cam.location=(1.1,-2.39,1.93)
aim(cam,(.42,-.08,1.45))
scene.render.resolution_x=1600
scene.render.resolution_y=840
scene.render.filepath='//Branchements-1994.png'
for a in bpy.context.screen.areas:
    if a.type=='VIEW_3D':
        a.spaces.active.region_3d.view_perspective='CAMERA'
        a.spaces.active.overlay.show_overlays=False
        a.spaces.active.shading.color_type='MATERIAL'
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(ROOT/'patches/Branchements-1994.blend'),compress=True)
print('BINDINGS',json.dumps(sources,ensure_ascii=False))
bpy.ops.render.render(write_still=True)
