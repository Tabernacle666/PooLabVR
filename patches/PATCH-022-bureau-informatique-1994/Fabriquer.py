"""blender -b -t 8 --python Fabriquer.py -- [dossier] [--sans-rendus]"""
import argparse
import json
import math
from pathlib import Path
import sys

import bpy
from mathutils import Vector


parser = argparse.ArgumentParser()
parser.add_argument("destination", nargs="?", type=Path, default=Path(__file__).resolve().parent)
parser.add_argument("--sans-rendus", action="store_true")
args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else [])
out = args.destination.resolve()
out.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = 'METRIC'
models = {}
collection = scene.collection
root = None


def material(name, color, roughness=.5, metal=0, emission=0):
    mat = bpy.data.materials.new(name)
    mat.diffuse_color = (*color, 1)
    mat.use_nodes = True
    shader = mat.node_tree.nodes.get("Principled BSDF")
    shader.inputs['Base Color'].default_value = (*color, 1)
    shader.inputs['Roughness'].default_value = roughness
    shader.inputs['Metallic'].default_value = metal
    shader.inputs['Emission Color'].default_value = (*color, 1)
    shader.inputs['Emission Strength'].default_value = emission
    return mat


ABS = {
    "creme": material("ABS_creme", (.73, .67, .54)),
    "ivoire": material("ABS_ivoire", (.77, .73, .62)),
    "jauni": material("ABS_jauni", (.68, .49, .26)),
    "beige": material("ABS_beige", (.59, .49, .36)),
    "blanc": material("ABS_blanc_casse", (.79, .79, .72)),
    "gris": material("ABS_gris_chaud", (.34, .33, .30)),
}
edge = material("Joints_ombre", (.078, .065, .049))
vent = material("Aeration_interieur", (.022, .020, .017))
white = material("Papier_etiquette", (.76, .72, .61))
ink = material("Encre_legendes", (.082, .086, .082))
steel = material("Acier_connecteurs", (.43, .47, .5), .34, .65)
rubber = material("Caoutchouc_alimentation", (.042, .041, .038))
cord = material("Gaine_gris_souris_clavier_video", (.35, .33, .30))
blue = material("VGA_bleu", (.024, .081, .39), .45)
green = material("Voyant_vert", (.047, .32, .079), .25, emission=.4)
recess_gray = material("Touches_gris_perle", (.41, .40, .37))
screen = material("CRT_SCREEN", (.034, .050, .044), .24)
for finish in ('creme', 'ivoire', 'jauni', 'beige', 'blanc', 'gris'):
    color = ABS[finish].diffuse_color[:3]
    ABS[finish + '_marques'] = material('Usure_' + finish, tuple(c*.72 for c in color), .71)


def link(obj, name, mat=None):
    obj.name = name
    if collection not in obj.users_collection:
        for source in list(obj.users_collection):
            source.objects.unlink(obj)
        collection.objects.link(obj)
    if root is not None:
        obj.parent = root
    if mat:
        obj.data.materials.append(mat)
    return obj


def geom(name, vertices, faces, mat, smooth=False):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(vertices, [], faces)
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    link(obj, name, mat)
    for polygon in mesh.polygons:
        polygon.use_smooth = smooth
    return obj


def box(name, center, size, mat, bevel=.001, segments=2):
    x, y, z = (d/2 for d in size)
    verts = [(-x,-y,-z),(x,-y,-z),(x,y,-z),(-x,y,-z),
             (-x,-y,z),(x,-y,z),(x,y,z),(-x,y,z)]
    faces = [(3,2,1,0),(0,1,5,4),(1,2,6,5),(2,3,7,6),(3,0,4,7),(4,5,6,7)]
    obj = geom(name, verts, faces, mat)
    obj.location = center
    if bevel:
        b = obj.modifiers.new("Arrondis de moulage", 'BEVEL')
        b.width, b.segments = bevel, segments
        n = obj.modifiers.new("Normales de surface", 'WEIGHTED_NORMAL')
        n.keep_sharp = True
    return obj


def cyl(name, pt, radius, length, mat, facing='Z', steps=16):
    verts = []
    for t in (-length/2, length/2):
        for i in range(steps):
            a = i * math.tau / steps
            x, y = radius * math.cos(a), radius * math.sin(a)
            verts.append((x,t,-y) if facing == 'Y' else (x,y,t))
    faces = [tuple(reversed(range(steps))),tuple(range(steps, steps*2))]
    faces += [(i,(i+1)%steps,(i+1)%steps+steps,i+steps) for i in range(steps)]
    obj = geom(name, verts, faces, mat)
    obj.location = pt
    for p in list(obj.data.polygons)[2:]:
        p.use_smooth = True
    return obj


def cable(name, points, mat, thickness=.0023):
    data = bpy.data.curves.new(name, 'CURVE')
    data.dimensions = '3D'
    data.resolution_u = 6
    data.bevel_resolution = 2
    data.bevel_depth = thickness
    spline = data.splines.new('BEZIER')
    spline.bezier_points.add(len(points)-1)
    for key, p in zip(spline.bezier_points, points):
        key.co = p
        key.handle_left_type = key.handle_right_type = 'AUTO'
    return link(bpy.data.objects.new(name, data), name, mat)


def label(text, location, size, mat=ink, angle=0):
    data = bpy.data.curves.new("Inscription " + text, 'FONT')
    data.body = text
    data.size = size
    data.resolution_u = 3
    obj = link(bpy.data.objects.new(text, data), text, mat)
    obj.location = location
    obj.rotation_euler.x = angle
    return obj


def rounded(width, height, radius, steps=5):
    result = []
    for i, (cx, cz) in enumerate(((1,1),(-1,1),(-1,-1),(1,-1))):
        for j in range(steps+1):
            a = (i+j/steps)*math.pi/2
            result.append((cx*(width/2-radius)+radius*math.cos(a),
                           cz*(height/2-radius)+radius*math.sin(a)))
    return result


def rings(name, profiles, z, mat, caps=False, reverse=False):
    loops = [[(x,y,z+v) for x,v in rounded(w,h,r)] for y,w,h,r in profiles]
    count = len(loops[0])
    faces = [(j*count+i, j*count+(i+1)%count, (j+1)*count+(i+1)%count, (j+1)*count+i)
             for j in range(len(loops)-1) for i in range(count)]
    if caps:
        faces += [tuple(reversed(range(count))),tuple(range((len(loops)-1)*count,len(loops)*count))]
    if reverse:
        faces = [tuple(reversed(face)) for face in faces]
    obj = geom(name, [p for loop in loops for p in loop], faces, mat)
    modifier = obj.modifiers.new("Arrondis du boîtier", 'BEVEL')
    modifier.width, modifier.segments = .0008, 2
    obj.modifiers.new("Normales de surface", 'WEIGHTED_NORMAL')
    return obj


def glass(w, h, y, z, curvature):
    across, up = 22, 18
    vertices = []
    for j in range(up+1):
        for i in range(across+1):
            u, v = i/across, j/up
            x, zz = 2*u-1, 2*v-1
            sx = x*math.sqrt(1-.10*abs(v*2-1)**8)
            sz = zz*math.sqrt(1-.10*abs(u*2-1)**8)
            vertices.append((sx*w/2, y-curvature*(1-.53*x*x-.47*zz*zz), z+sz*h/2))
    faces = [(j*(across+1)+i,j*(across+1)+i+1,(j+1)*(across+1)+i+1,(j+1)*(across+1)+i)
             for j in range(up) for i in range(across)]
    obj = geom("CRT_SCREEN", vertices, faces, screen, True)
    uv = obj.data.uv_layers.new(name="ScreenUV")
    for polygon in obj.data.polygons:
        for index in polygon.loop_indices:
            ix = obj.data.loops[index].vertex_index
            uv.data[index].uv = ((ix%(across+1))/across,(ix//(across+1))/up)
    obj["surface"] = "VGA 4:3, UV 0..1, bouton + réglages en géométrie distincte"
    return obj


def begin(name, family, finish, **metadata):
    global collection, root
    collection = bpy.data.collections.new(name)
    scene.collection.children.link(collection)
    root = bpy.data.objects.new(name, None)
    collection.objects.link(root)
    root.empty_display_size = .035
    root["famille"], root["finition"] = family, finish
    models[name] = {"root":root, "collection":collection, "famille":family, "finition":finish, **metadata}


def rear_vga(w, back, z):
    x = .22*w
    box("Blindage_HD15", (x,back+.002,z), (.033,.005,.014), steel)
    box("Port_VGA_bleu", (x,back+.005,z), (.019,.003,.009), blue)
    for row in range(3):
        for pin in range(5):
            cyl("HD15_alveole", (x+(pin-2)*.003+(row%2)*.0006,back+.0066,z+(row-1)*.0025),
                .00047,.0004,vent,'Y',8)
    for side in (-1,1):
        cyl("Vis_VGA", (x+side*.013,back+.006,z), .0024,.002,steel,'Y',6)
    # Extrémité libre pour laisser la prise de l’écran lisible.
    box("VGA_coque_male", (x+.045,back+.039,.009), (.034,.020,.014), blue, .003)
    box("VGA_blindage_male", (x+.045,back+.052,.009), (.019,.009,.008), steel, .001)
    for side in (-1,1):
        cyl("VGA_molette", (x+.045+side*.013,back+.049,.009), .0027,.012,cord,'Y',10)
    cable("CABLE_VGA", [(x+.045,back+.027,.009),(x+.03,back-.009,.006),
                       (x+.087,back-.034,.006),(x+.119,back+.026,.006),
                       (x+.106,back+.165,.006)], cord, .0032)


def monitor(name, tube, diagonal, finish, w, d, chin, retro):
    begin(name, "CRT", finish, diagonale_nominale_po=tube, diagonale_visible_po=diagonal)
    sw = diagonal*.0254*.8
    sh = diagonal*.0254*.6
    h = sh + chin + .030
    front, back = -.078, d-.078
    center = h/2+.042
    tint = ABS[finish]
    seam = front + .039
    # The last two rings form the opening and the lip, leaving the glass independent.
    rings("Facade_ABS", [(seam,w-.008,h-.007,.028),(front+.013,w,h,.030),
                          (front,w-.017,h-.016,.025),(front-.001,sw+.015,sh+.015,.019),
                          (front+.006,sw+.003,sh+.003,.014)], center, tint)
    # Fill the vertical offset at the chin with a faceplate whose upper edge follows the aperture.
    chin_height = (h-sh)/2-.008
    if chin_height > 0:
        box("Bandeau_commandes", (0,front+.0005,center-sh/2-chin_height/2-.005),
            (w-.041,.011,chin_height), tint, .003)
    glass(sw+.004, sh+.003, front+.005, center, .010 if retro else .006)
    rings("Joint_coque", [(seam-.001,w-.008,h-.007,.028),(seam+.003,w-.009,h-.008,.027)],
          center, edge, reverse=True)
    rings("Coque_arriere_ABS", [(seam+.003,w-.010,h-.008,.027),
          (front+d*.38,w-.026,h-.024,.034),(front+d*.77,w*.86,h*.87,.040),
          (back-.015,w*.72,h*.73,.038),(back,w*.70,h*.70,.034)], center, tint, True, True)
    # Dark recessed gaps between molded ribs. The surround is visibly proud of the inset.
    vent_z = center+.20*h
    panel_w, panel_h = .49*w, .16*h
    box("Fond_aeration", (0,back+.001,vent_z), (panel_w,.002,panel_h), vent, .002)
    for i in range(4):
        z = vent_z+(i-1.5)*panel_h/4
        box("Ailette_arriere", (0,back+.0035,z), (panel_w,.005,panel_h*.104), tint, .0012)
    for i in range(8):
        x = (i-3.5)*panel_w/8
        box("Nervure_arriere", (x,back+.003,vent_z), (.002,.005,panel_h), tint, .0006)
    # Vent field over the rear shoulder, tangent to the tapered upper shell.
    for i in range(19):
        x = (i-9)*w*.036
        v = box("Fente_epaule", (x,front+d*.56,center+h*.447),
                (.0038,d*.216,.0014), vent, .0006)
        v.rotation_euler.x = -.14
    for side in (-1,1):
        box("Pied_caoutchouc", (side*.055,front+.11,.003), (.052,.095,.006), rubber)
    box("Socle_pivot", (0,front+d*.45,.019), (w*.60,d*.60,.032), tint, .014, 4)
    cyl("Bague_inclinaison", (0,front+d*.45,.034), w*.18,.014,edge)
    zc = center-h/2+.016
    cy = front-.0065
    cyl("POWER", (.39*w,cy,zc), .007,.006,ABS['gris'],'Y',24)["commande"] = "POWER"
    cyl("POWER_LED", (.345*w,cy,zc), .0022,.003,green,'Y')["commande"] = "POWER_LED"
    for x, name_ctrl, legend in ((.20*w,"CONTRAST","CONT"),(.27*w,"BRIGHTNESS","BRI")):
        cyl(name_ctrl,(x,cy,zc),.0043,.005,ABS["beige"],'Y',16)["commande"] = name_ctrl
        label(legend,(x-.007,cy,zc+.007),.0041,angle=math.pi/2)
    label({14:"VISTA  ::  14",15:"VISTA  ::  15",17:"VISTA  ::  17"}[tube],
          (-.42*w,cy,zc-.003), .009, angle=math.pi/2)
    z_port = center-h*.24
    x_power = -.20*w
    box("Etiquette_de_serie", (-w*.106,back+.002,z_port+.040), (.119,.003,.030), white)
    for i, inscription in enumerate(("VISTA / CRT DISPLAY","120 V ~   50/60 Hz","S/N 94  071  028")):
        # Viewed from the rear, local lettering advances towards -X.
        l = label(inscription,(-w*.106+.052,back+.004,z_port+.048-.008*i),.006,angle=math.pi/2)
        l.rotation_euler.z = math.pi
    box("Prise_IEC", (x_power,back+.002,z_port), (.031,.006,.023), vent, .002)
    box("Fiche_IEC", (x_power,back+.009,z_port), (.024,.017,.016), rubber, .002)
    cable("CABLE_ALIMENTATION", [(x_power,back+.017,z_port),(x_power-.008,back+.046,z_port-.013),
          (x_power-.046,back+.059,.008),(x_power-.088,back+.014,.005),
          (x_power-.125,back+.044,.005),(x_power-.097,back+.162,.005)], rubber, .0038)
    box("Fiche_NEMA", (x_power-.097,back+.173,.007), (.024,.026,.014), rubber, .003)
    for side in (-1,1):
        box("Lame_NEMA", (x_power-.097+side*.006,back+.189,.007), (.002,.012,.006), steel, .0004)
    rear_vga(w,back,z_port)
    if finish in ('jauni','beige'):
        wear = ABS[finish+'_marques']
        for i in range(5):
            x = -.075 + i*.003
            cable("Trace_ancienne_friction", [(x,front-.0055,zc-.006),
                  (x+.007,front-.0055,zc-.0056),(x+.009,front-.0055,zc-.0058)], wear, .00017)

def plug(name, x, y, serial=False):
    if serial:
        box(name, (x,y,.009), (.032,.026,.015), ABS["gris"], .003)
        box("Blindage_DB9", (x,y+.016,.009), (.018,.008,.010), steel, .001)
        for i in range(9):
            cyl("Broche_DB9",(x+(i%5-2)*.0026,y+.021,.009+(i//5-.5)*.003),
                .0004,.003,steel,'Y',8)
    else:
        cyl(name, (x,y,.007), .0065,.021, ABS["gris"], 'Y')
        cyl("Blindage_DIN", (x,y+.013,.007), .0051,.007,steel,'Y')
        cyl("Insert_DIN", (x,y+.017,.007), .0046,.001,edge,'Y')


def keyboard(name, finish, compact=False):
    begin(name, "CLAVIER", finish, connecteur="Mini-DIN_6" if compact else "DIN_5")
    tint = ABS[finish]
    w, d = (.398,.157) if compact else (.465,.181)
    box("Logement_clavier", (0,0,.014),(w,d,.027),tint,.007,3)
    box("Joint_clavier", (0,0,.010),(w+.0007,d+.0007,.0024),edge,.001)
    box("Fond_de_touches",(0,-.003,.027),(w-.022,d-.035,.003),edge,.003)
    pitch = .0178 if compact else .0185
    legends = []
    keys = []
    def key(x, y, legend, units=1, accent=False, lower=None, rows=1):
        z = .032 + .035*y
        bottom_x, bottom_y = pitch*units-.0012, pitch*rows-.0014
        top_x, top_y = bottom_x-.0028, bottom_y-.0034
        verts = [(xx*sx/2,yy*sy/2,zz) for sx,sy,zz in
                 ((bottom_x,bottom_y,0),(top_x,top_y,.008))
                 for xx,yy in ((-1,-1),(1,-1),(1,1),(-1,1))]
        faces = [(3,2,1,0),(0,1,5,4),(1,2,6,5),(2,3,7,6),(3,0,4,7),(4,5,6,7)]
        mat = recess_gray if accent else ABS["blanc"]
        if finish == "beige" and legend in ("E","S","A","Enter",""):
            mat = ABS["creme"]
        k = geom("Touche " + (legend or "Espace"), verts, faces, mat)
        k.location = x,y,z
        keys.append(k)
        if legend:
            size = .0036 if len(legend) > 2 else .0048
            legends.append(label(legend,(x-top_x/2+.0013,y+.0002,z+.0082),size))
        if lower:
            legends.append(label(lower,(x-top_x/2+.0013,y-.0050,z+.0082),.0041))

    first = -w/2+.019
    for row, row_keys in enumerate((
        [("~",1),("1",1),("2",1),("3",1),("4",1),("5",1),("6",1),("7",1),("8",1),
         ("9",1),("0",1),("-",1),("=",1),("Backspace",2)],
        [("Tab",1.5)]+[(x,1) for x in "QWERTYUIOP[]"]+[("\\",1.5)],
        [("Caps",1.75)]+[(x,1) for x in "ASDFGHJKL;'"]+[("Enter",2.25)],
        [("Shift",2.25)]+[(x,1) for x in "ZXCVBNM,./"]+[("Shift",2.75)],
        [("Ctrl",1.5),("Alt",1.5),("",9),("Alt",1.5),("Ctrl",1.5)]
    )):
        x = first
        for legend, units in row_keys:
            key(x+pitch*units/2,.018-row*pitch,legend,units,
                accent=units>1 and bool(legend))
            x += pitch*units
    for i, legend in enumerate(["Esc"]+["F"+str(k) for k in range(1,13)]):
        key(first+(.5+i+.35*((i+3)//4))*pitch,.054,legend,accent=i==0)
    nav = first+15.6*pitch
    for i,s in enumerate(("PrtSc","Scroll","Pause")):
        key(nav+i*pitch,.054,s,accent=True)
    for row, row_symbols in enumerate((("Ins","Home","PgUp"),("Del","End","PgDn"))):
        for i,s in enumerate(row_symbols):
            key(nav+i*pitch,.018-row*pitch,s,accent=True)
    for i,s in enumerate(("←","↓","→")):
        key(nav+i*pitch,.018-4*pitch,s,accent=True)
    key(nav+pitch,.018-3*pitch,"↑",accent=True)
    if not compact:
        pad = first+19.1*pitch
        for row, numbers in enumerate((("Num","/","*","-"),("7","8","9","+"),
                  ("4","5","6"),("1","2","3","Enter"))):
            for i,s in enumerate(numbers):
                tall = s in ('+','Enter')
                key(pad+i*pitch,.018-(row+.5*tall)*pitch,s,accent=i==3 or row==0,
                    rows=2 if tall else 1)
        key(pad+pitch/2,.018-4*pitch,"0",2)
        key(pad+2*pitch,.018-4*pitch,".")
    for i in range(3):
        box("Temoin_clavier",(w/2-.057+i*.015,.057,.0277),(.006,.002,.002),
            green if i==0 else edge,.0004)
    label(("COMPACT" if compact else "ENHANCED"),
          (w/2-.067,.068,.0278),.005)
    # Group the legends and the molded keys per material for clean game imports.
    bpy.ops.object.select_all(action='DESELECT')
    for l in legends:
        l.select_set(True)
    bpy.context.view_layer.objects.active = legends[0]
    bpy.ops.object.convert(target='MESH')
    bpy.ops.object.join()
    bpy.context.object.name = "Legendes_clavier"
    for mat in {o.data.materials[0] for o in keys}:
        batch = [o for o in keys if o.data.materials[0] == mat]
        bpy.ops.object.select_all(action='DESELECT')
        for k in batch:
            k.select_set(True)
        bpy.context.view_layer.objects.active = batch[0]
        keys = [o for o in keys if o not in batch]
        bpy.ops.object.join()
        bpy.context.object.name = "Touches_" + mat.name
    cable("CABLE_CLAVIER", [(0,d/2,.012),(.015,d/2+.028,.009),(.073,d/2+.038,.005),
          (.11,d/2+.092,.005),(.081,d/2+.136,.005),(.10,d/2+.181,.007)], cord)
    plug("Fiche_MiniDIN6" if compact else "Fiche_DIN5",.10,d/2+.191)


def mouse_base_z(i, across):
    return .009-.006*math.sin(math.pi*i/across)**.6


def mouse_top(name, stations, w, length, mat, a, b, is_base=False):
    """Loft the mouse along its length. Cross-sections share the switch edges."""
    vertices = []
    across = 14
    for sy, width, height in stations:
        for i in range(across+1):
            t = a+(b-a)*i/across
            crown = max(0, 1-t*t)
            z = .009 + height*crown**.65
            if is_base:
                z = mouse_base_z(i, across)
            vertices.append((t*width*w/2,sy*length,z))
    faces = [(j*(across+1)+i,j*(across+1)+i+1,(j+1)*(across+1)+i+1,(j+1)*(across+1)+i)
             for j in range(len(stations)-1) for i in range(across)]
    if is_base:
        faces = [tuple(reversed(face)) for face in faces]
    obj = geom(name, vertices, faces, mat, True)
    solid = obj.modifiers.new("Epaisseur moulée", 'SOLIDIFY')
    solid.thickness = .001
    return obj


def mouse(name, finish, shape):
    serial = shape != 'compact'
    begin(name, "SOURIS", finish, connecteur="DB9" if serial else "Mini-DIN_6",
          boutons=3 if shape=="compact" else 2)
    w, length = (.064,.114) if shape=='ms' else ((.066,.111) if shape=='wedge' else (.057,.092))
    height = .029 if shape=='ms' else (.024 if shape=='wedge' else .020)
    style = {
        'ms': [(-.5,.48,0),(-.46,.77,.45),(-.34,.97,.88),(-.17,1,1),(.02,.95,.92),
               (.12,.91,.81),(.24,.89,.64),(.41,.86,.45),(.48,.72,.28),(.5,.56,0)],
        'wedge': [(-.5,.62,0),(-.46,.83,.62),(-.33,.88,1),(-.16,.92,.91),(.02,.97,.74),
               (.12,1,.65),(.24,1,.48),(.43,1,.32),(.49,.9,.23),(.5,.8,0)],
        'compact': [(-.5,.4,0),(-.46,.68,.43),(-.34,.9,.81),(-.17,1,1),(.02,.98,.89),
               (.12,.94,.83),(.24,.89,.76),(.41,.73,.53),(.48,.53,.3),(.5,.35,0)]
    }[shape]
    sections = [(y,s,z*height) for y,s,z in style]
    mouse_top("Semelle", sections,w,length,ABS['gris'],-1,1,is_base=True)
    for j in (0,-1):
        y, width, _ = sections[j]
        across = 14
        rim = [(w*width*(i/across-.5),y*length,mouse_base_z(i,across)) for i in range(across+1)]
        rim += [(x,yy,.009) for x,yy,z in reversed(rim)][1:-1]
        face = tuple(range(len(rim)))
        geom("Rebord_semelle",rim,[face if j==0 else tuple(reversed(face))],ABS['gris'])
    mouse_top("Coque", sections[:6],w,length,ABS[finish],-1,1)
    mouse_top("Fond_des_boutons", [(y,s,z-.0014) for y,s,z in sections[5:]],w,length,edge,-1,1)
    button_sections = [(y+(.007 if j==0 else 0),s,z) for j,(y,s,z) in enumerate(sections[5:])]
    split = .30 if shape=='compact' else 0
    mouse_top("Bouton_gauche",button_sections,w,length,recess_gray,-1,-split-.017)
    mouse_top("Bouton_droit",button_sections,w,length,recess_gray,split+.017,1)
    if shape=='compact':
        mouse_top("Bouton_central",button_sections,w,length,ABS['gris'],-split+.017,split-.017)
    else:
        mark = label("Microsoft" if shape=='ms' else "SERIAL",(-.012,-.027,.010+.98*height),
                    .0056)
        mark.rotation_euler.x = .33
    cyl("Anneau_de_bille",(0,-.006,.0022),.012,.002,edge,steps=32)
    cyl("Bille_caoutchouc",(0,-.006,.0013),.008,.002,rubber,steps=24)
    for side in (-1,1):
        box("Patin",(side*w*.24,-length*.32,.002),(.009,.008,.002),rubber,.0012)
        box("Patin",(side*w*.30,length*.32,.002),(.009,.007,.002),rubber,.0012)
    cyl("Passe_fil",(0,length*.50,.010),.0037,.010,ABS['gris'],'Y')
    cable("CABLE_SOURIS", [(0,length*.54,.010),(.006,length*.72,.006),
        (.035,length*.82,.004),(.045,length*1.12,.004),(.022,length*1.45,.004),
        (.069,length*1.95,.007)],cord,.0018)
    plug("Fiche_DB9" if serial else "Fiche_MiniDIN6",.069,length*1.95+.013,serial)


monitor("CRT14_Vista_Ivoire",14,13,"ivoire",.355,.341,.064,True)
monitor("CRT14_Vista_Jauni",14,13,"jauni",.355,.341,.064,True)
monitor("CRT15_Vista_Creme",15,14,"creme",.375,.378,.078,True)
monitor("CRT15_Vista_Beige",15,14,"beige",.375,.378,.078,True)
monitor("CRT17_Vista_Ivoire",17,16,"ivoire",.425,.434,.071,False)
keyboard("Clavier_101_DIN_Blanc", "blanc")
keyboard("Clavier_101_DIN_Use", "beige")
keyboard("Clavier_Compact_PS2", "ivoire", compact=True)
mouse("Souris_Microsoft_2B_Serie", "blanc", "ms")
mouse("Souris_Angulaire_2B_Serie", "beige", "wedge")
mouse("Souris_Compacte_3B_PS2", "ivoire", "compact")

collection = scene.collection
root = None
stage = bpy.data.collections.new("Studio — hors export")
scene.collection.children.link(stage)
collection = stage
surface = material("Studio_stratifie_bleu_gris",(.075,.11,.14),.72)
box("Table_studio", (0,0,-.037),(200,200,.074),surface,0)
scene.world = bpy.data.worlds.new("Studio")
scene.world.use_nodes = True
scene.world.node_tree.nodes["Background"].inputs["Color"].default_value = (.30,.36,.44,1)
scene.world.node_tree.nodes["Background"].inputs["Strength"].default_value = .37


def point_at(obj, pt):
    obj.rotation_euler = (Vector(pt)-obj.location).to_track_quat('-Z','Y').to_euler()


def area(name, position, aim, power, size, color):
    data = bpy.data.lights.new(name,'AREA')
    data.energy, data.shape, data.size, data.color = power, 'DISK', size, color
    light = link(bpy.data.objects.new(name,data),name)
    light.location = position
    point_at(light,aim)


area("Grand diffusant",(-.82,-.49,1.51),(0,0,.15),75,1.12,(1,.89,.75))
area("Remplissage",(.98,-.08,.86),(0,0,.10),59,.93,(.77,.88,1))
area("Contrejour",(.15,.92,1.15),(0,0,.17),78,.82,(1,.77,.55))
cam = link(bpy.data.objects.new("Produit",bpy.data.cameras.new("Produit")),"Produit")
cam.data.type = 'ORTHO'
scene.camera = cam
scene.render.engine = 'CYCLES'
scene.cycles.samples = 64
scene.cycles.use_denoising = False
scene.render.image_settings.file_format = 'JPEG'
scene.render.image_settings.quality = 89
scene.render.resolution_x = 1500
scene.render.resolution_y = 940
scene.render.resolution_percentage = 100
scene.view_settings.view_transform = 'AgX'


def configure_view(camera, target, scale):
    cam.location = camera
    point_at(cam,target)
    cam.data.ortho_scale = scale
    for screen_area in bpy.data.screens:
        for area_item in screen_area.areas:
            if area_item.type == 'VIEW_3D':
                view = area_item.spaces.active.region_3d
                view.view_distance = scale
                view.view_location = target
                view.view_rotation = cam.rotation_euler.to_quaternion()
                area_item.spaces.active.shading.color_type = 'MATERIAL'


def pose(name, position, degrees=0):
    obj = models[name]["root"]
    obj.location = position
    obj.rotation_euler.z = math.radians(degrees)


def show(*names):
    for name, asset in models.items():
        asset["collection"].hide_render = name not in names
        asset["collection"].hide_viewport = name not in names


show("CRT14_Vista_Jauni","CRT15_Vista_Creme","CRT17_Vista_Ivoire",
     "Clavier_101_DIN_Blanc","Clavier_Compact_PS2","Souris_Microsoft_2B_Serie",
     "Souris_Angulaire_2B_Serie","Souris_Compacte_3B_PS2")
pose("CRT14_Vista_Jauni",(-.462,.054,0),12)
pose("CRT15_Vista_Creme",(0,.105,0),-4)
pose("CRT17_Vista_Ivoire",(.483,.14,0),-15)
pose("Clavier_101_DIN_Blanc",(-.268,-.231,0),6)
pose("Clavier_Compact_PS2",(.358,-.227,0),-11)
pose("Souris_Microsoft_2B_Serie",(.623,-.253,0),-18)
pose("Souris_Angulaire_2B_Serie",(-.554,-.221,0),18)
pose("Souris_Compacte_3B_PS2",(.014,-.261,0),-11)
# Stage the hidden variants off to the side for convenient inspection.
pose("CRT14_Vista_Ivoire",(-.94,.06,0))
pose("CRT15_Vista_Beige",(1.01,.11,0))
pose("Clavier_101_DIN_Use",(-.93,-.23,0))
configure_view((.38,-2.48,1.18),(.015,.103,.16),1.67)
bpy.ops.object.select_all(action='DESELECT')
bpy.context.preferences.filepaths.save_version = 0
bpy.ops.wm.save_as_mainfile(filepath=str(out / "Bureau-informatique-1994.blend"),compress=True)


def render(name):
    scene.render.filepath = str(out/(name+".jpg"))
    bpy.ops.render.render(write_still=True)


if not args.sans_rendus:
    render("Apercu")
    show("CRT17_Vista_Ivoire","Souris_Microsoft_2B_Serie","Clavier_101_DIN_Use")
    pose("CRT17_Vista_Ivoire",(.0,-.055,0),-9)
    pose("Souris_Microsoft_2B_Serie",(-.239,.287,0),-135)
    pose("Clavier_101_DIN_Use",(.12,.505,0),164)
    configure_view((.69,1.65,1.10),(-.043,.265,.136),.90)
    render("Detail")

# Preserve parametric cables in Blender. Tessellate only the outgoing copies.
output_models = out / "GLB"
output_models.mkdir(exist_ok=True)
index = []
for name, info in models.items():
    show(name)
    obj = info["root"]
    obj.location = (0,0,0)
    obj.rotation_euler.z = 0
    bpy.context.view_layer.update()
    bpy.ops.object.select_all(action='DESELECT')
    parts = [o for o in info["collection"].objects if o.type in {'MESH','CURVE','FONT'}]
    for item in parts:
        item.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.convert(target='MESH')
    bpy.ops.object.select_all(action='DESELECT')
    separate = ("CRT_SCREEN", "CABLE_", "Port_VGA", "Prise_IEC", "Fiche_",
                "VGA_coque_male", "Bouton_")
    fixed = [o for o in info["collection"].objects
             if o.type == 'MESH' and "commande" not in o and not o.name.startswith(separate)]
    if fixed:
        for item in fixed:
            item.select_set(True)
        bpy.context.view_layer.objects.active = fixed[0]
        bpy.ops.object.join()
        fixed[0].name = "Corps_et_details_fixes"
    for item in info["collection"].objects:
        item.select_set(True)
    filepath = output_models / (name+".glb")
    bpy.ops.export_scene.gltf(filepath=str(filepath), export_format='GLB',
            use_selection=True, export_apply=True, export_extras=True)
    index.append({"fichier":"GLB/"+filepath.name,"id":name,
                  **{k:v for k,v in info.items() if k not in {'root','collection'}}})
(out/"Catalogue.json").write_text(json.dumps(index, ensure_ascii=False, indent=2)+"\n",encoding="utf-8")
