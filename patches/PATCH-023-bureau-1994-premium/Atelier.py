"""Mesh, finish, and cable tools for the 1994 office library (metres)."""
import math
from math import cos, pi, sin
from functools import lru_cache

import bmesh
import bpy
from mathutils import Matrix, Vector

COLLECTION = None


def place(obj, parent=None, location=(0, 0, 0), rotation=(0, 0, 0)):
    if COLLECTION not in obj.users_collection:
        COLLECTION.objects.link(obj)
    for collection in list(obj.users_collection):
        if collection != COLLECTION:
            collection.objects.unlink(obj)
    obj.parent = parent
    obj.location = location
    obj.rotation_euler = rotation
    return obj


def empty(name, parent=None, location=(0, 0, 0), rotation=(0, 0, 0)):
    obj = place(bpy.data.objects.new(name, None), parent, location, rotation)
    obj.empty_display_type = 'PLAIN_AXES'
    obj.empty_display_size = .008 if parent else .035
    return obj


def material(name, color, roughness=.37, metal=0, grain=0, oxide=0):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    mat.diffuse_color = (*color, 1)
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links
    bsdf = nodes.get('Principled BSDF')
    bsdf.inputs['Base Color'].default_value = (*color, 1)
    bsdf.inputs['Roughness'].default_value = roughness
    bsdf.inputs['Metallic'].default_value = metal
    coords = None
    if grain or oxide:
        coords = nodes.new('ShaderNodeTexCoord')
        coords.location = (-780, -40)
    if grain:
        noise = nodes.new('ShaderNodeTexNoise')
        noise.location = (-560, -210)
        noise.inputs['Scale'].default_value = 5700
        noise.inputs['Detail'].default_value = 2
        links.new(coords.outputs['Object'], noise.inputs['Vector'])
        bump = nodes.new('ShaderNodeBump')
        bump.label = 'Grain du moule'
        bump.location = (-210, -170)
        bump.inputs['Strength'].default_value = grain
        bump.inputs['Distance'].default_value = .00013
        links.new(noise.outputs['Fac'], bump.inputs['Height'])
        links.new(bump.outputs['Normal'], bsdf.inputs['Normal'])
    if oxide:
        fade = nodes.new('ShaderNodeTexNoise')
        fade.inputs['Scale'].default_value = 14
        fade.inputs['Detail'].default_value = 2
        fade.location = (-560, 215)
        links.new(coords.outputs['Object'], fade.inputs['Vector'])
        ramp = nodes.new('ShaderNodeValToRGB')
        ramp.label = 'Oxydation et variations du plastique'
        ramp.location = (-310, 215)
        ramp.color_ramp.elements[0].position = .19
        ramp.color_ramp.elements[0].color = (*(c * 1.025 for c in color), 1)
        ramp.color_ramp.elements[1].position = .86
        ramp.color_ramp.elements[1].color = (color[0], color[1]*(1-oxide*.44), color[2]*(1-oxide), 1)
        links.new(fade.outputs['Fac'], ramp.inputs[0])
        links.new(ramp.outputs['Color'], bsdf.inputs['Base Color'])
    return mat


def mesh(name, verts, faces, mat=None, parent=None, location=(0, 0, 0), smooth=False, recalc=True):
    data = bpy.data.meshes.new(name)
    data.from_pydata(verts, [], faces)
    if recalc:
        bm = bmesh.new()
        bm.from_mesh(data)
        bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
        bm.to_mesh(data)
        bm.free()
    data.update()
    obj = place(bpy.data.objects.new(name, data), parent, location)
    if mat:
        data.materials.append(mat)
    if smooth:
        for poly in data.polygons:
            poly.use_smooth = True
    return obj


def rounded(width, height, radius, steps=8):
    radius = min(radius, width*.498, height*.498)
    # Counterclockwise in the section plane.
    corners = ((1, 1), (-1, 1), (-1, -1), (1, -1))
    return [(x*(width/2-radius) + radius*cos((k + i/steps)*pi/2),
             y*(height/2-radius) + radius*sin((k + i/steps)*pi/2))
            for k, (x, y) in enumerate(corners) for i in range(steps+1)]


def ring_faces(n, rings, caps=True, cyclic=False):
    faces = [(j*n+i, j*n+(i+1)%n, ((j+1)%rings)*n+(i+1)%n, ((j+1)%rings)*n+i)
             for j in range(rings if cyclic else rings-1) for i in range(n)]
    if caps:
        faces += [tuple(reversed(range(n))), tuple(range((rings-1)*n, rings*n))]
    return faces


def loft(name, sections, mat, parent, axis='Z', caps=True, cyclic=False,
         smooth=True, steps=8):
    # Each section is (axis position, width, height, corner radius, lateral offset, height offset).
    rings = []
    for level, w, h, radius, ax, av in sections:
        coords = [(x+ax, y+av) for x,y in rounded(w,h,radius,steps)]
        rings.append([(x,y,level) if axis == 'Z' else (x,level,y) for x,y in coords])
    count = len(rings[0])
    obj = mesh(name, sum(rings, []), ring_faces(count,len(rings),caps,cyclic), mat, parent, smooth=smooth)
    if caps:
        for poly in list(obj.data.polygons)[-2:]:
            poly.use_smooth = False
    return obj


def box(name, location, size, radius, mat, parent, rotation=(0, 0, 0), segments=4):
    half = [v/2 for v in size]
    corners = [(x*half[0], y*half[1], z*half[2])
               for z in (-1,1) for y in (-1,1) for x in (-1,1)]
    obj = mesh(name, corners, [(0,2,3,1),(4,5,7,6),(0,1,5,4),(3,2,6,7),(2,0,4,6),(1,3,7,5)],
               mat, parent, location)
    obj.rotation_euler = rotation
    if radius:
        modifier = obj.modifiers.new('Rayon de moulage', 'BEVEL')
        modifier.width = radius
        modifier.segments = segments
        modifier.affect = 'EDGES'
        modifier.harden_normals = True
    return obj


def tube(name, parent, location, radius, length, mat, axis=(0,0,1),
         bore=0, radius_end=None, segments=28):
    section = [(-length/2, radius), (length/2, radius if radius_end is None else radius_end)]
    if bore:
        section += [(length/2,bore),(-length/2,bore)]
    verts = [(r*cos(i*2*pi/segments), r*sin(i*2*pi/segments), z)
             for z,r in section for i in range(segments)]
    obj = mesh(name, verts, ring_faces(segments,len(section),caps=not bore,cyclic=bool(bore)),
               mat, parent, location, True)
    if bore:
        for poly in obj.data.polygons:
            if (poly.index//segments)%2:
                poly.use_smooth = False
    else:
        for poly in list(obj.data.polygons)[-2:]:
            poly.use_smooth = False
    obj.rotation_euler = Vector(axis).to_track_quat('Z','Y').to_euler()
    return obj


def finish(obj, modifier):
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.modifier_apply(modifier=modifier.name)


def cut(obj, tools):
    bpy.context.view_layer.update()
    inv = obj.matrix_world.inverted()
    verts, faces = [], []
    for cutter in tools:
        matrix = inv @ cutter.matrix_world
        offset = len(verts)
        verts.extend(matrix @ v.co for v in cutter.data.vertices)
        faces.extend(tuple(offset+i for i in p.vertices) for p in cutter.data.polygons)
        bpy.data.objects.remove(cutter, do_unlink=True)
    tool = mesh('Outil de découpe', verts, faces)
    cutter = obj.modifiers.new('Ouvertures de ventilation', 'BOOLEAN')
    cutter.operation = 'DIFFERENCE'
    cutter.solver = 'EXACT'
    cutter.object = tool
    finish(obj, cutter)
    bpy.data.objects.remove(tool, do_unlink=True)


@lru_cache(maxsize=None)
def glyph(text, mat, align):
    data = bpy.data.curves.new('Source légende', 'FONT')
    data.body = text
    data.size = 1
    data.align_x = align
    data.align_y = 'CENTER'
    temp = place(bpy.data.objects.new('Source légende', data))
    bpy.context.view_layer.update()
    render_mesh = bpy.data.meshes.new_from_object(temp.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    render_mesh.name = 'Légende '+text
    render_mesh.materials.append(mat)
    bpy.data.objects.remove(temp, do_unlink=True)
    bpy.data.curves.remove(data)
    return render_mesh


def legend(name, text, size, mat, parent, location, rotation=(0,0,0), align='CENTER'):
    obj = place(bpy.data.objects.new(name, glyph(text,mat,align)),parent,location,rotation)
    obj.scale = (size,)*3
    return obj


def screw(name, parent, location, axis, radius, metal, black):
    pivot = empty(name,parent,location,Vector(axis).to_track_quat('Z','Y').to_euler())
    tube('Tête de vis',pivot,(0,0,0),radius*.93,radius*.55,metal)
    for sign in (-1,1):
        # Cross impressions are drawn in the slightly recessed crown.
        box('Empreinte de vis',(0,0,radius*.281),(radius*1.25,radius*.27,radius*.018),
            0,black,pivot,(0,0,sign*pi/4))
    return pivot


def cable(name, parent, points, radius, mat):
    data = bpy.data.curves.new(name,'CURVE')
    data.dimensions = '3D'
    data.fill_mode = 'FULL'
    data.resolution_u = 18
    data.bevel_resolution = 4
    data.bevel_depth = radius
    data.use_fill_caps = True
    line = data.splines.new('BEZIER')
    line.bezier_points.add(len(points)-1)
    for key, xyz in zip(line.bezier_points,points):
        key.co = xyz
        key.handle_left_type = 'AUTO'
        key.handle_right_type = 'AUTO'
    # Align the end tangents with the plug axes; constrain sag at deck level.
    for a,b in zip(line.bezier_points,list(line.bezier_points)[1:]):
        floor = min(a.co.z, b.co.z)
        for point, side in ((a, 'right'), (b,'left')):
            v = getattr(point,'handle_'+side).copy()
            if v.z < floor:
                setattr(point,'handle_'+side+'_type','FREE')
                v.z = floor
                setattr(point,'handle_'+side,v)
    obj = place(bpy.data.objects.new(name,data),parent)
    data.materials.append(mat)
    obj['rayon_m'] = radius
    return obj


def socket_face(name,parent,y,w,h,mat,z=0):
    return box(name,(0,y,z),(w,.0016,h),.0006,mat,parent)


def d_shape(width, height):
    return [(-width*.50,height*.5),(width*.50,height*.5),
            (width*.405,-height*.5),(-width*.405,-height*.5)]


def d_sub(name, parent, location, angle, pin_type, palette, socket=False):
    """Plug origin is the point where the jacket meets the strain relief."""
    pivot = empty(name,parent,location,(0,0,angle))
    pivot['specification'] = pin_type + (' prise' if socket else ' fiche')
    hd = pin_type == 'HD15'
    large = pin_type == 'DA15'
    width = .024 if large else .017
    pinrows = (5,5,5) if hd else (8,7) if large else (5,4)
    pitch = .00228 if hd else .00277
    near, far = (.0003,.0035) if socket else (.030,.036)
    boot = palette['blue'] if hd else palette['jacket']
    if not socket:
        box('Capot moulé',(0,.020,0),(width+.014,.022,.0135),.003,boot,pivot)
        tube('Manchon anti-traction',pivot,(0,.006,0),.0036,.012,boot,(0,1,0))
        for i in range(5):
            tube('Nervure du manchon',pivot,(0,.0015+.002*i,0),.0039,.00065,boot,(0,1,0))
    pinface = palette['blue'] if hd else palette['electrical']
    socket_face('Bride de fixation',pivot,near-.0005,width+.012,.0095,palette['steel'])
    # Continuous keyed D-shaped shield and independent insert.
    outer,inner = d_shape(width,.0083), d_shape(width-.0014,.0068)
    rings = [[(x,y,z) for x,z in points] for y,points in
             ((near,outer),(far,outer),(far,inner),(near,inner))]
    mesh('Blindage D-sub',sum(rings,[]),ring_faces(4,4,False,True),palette['steel'],pivot)
    socket_face('Isolant',pivot,far-(.001 if socket else .0048),width-.0037,.0061,pinface)
    for r,count in enumerate(pinrows):
        z = ((len(pinrows)-1)/2-r)*(.00194 if hd else .00265)
        for c in range(count):
            x = (c-(count-1)/2)*pitch + (.00044 if hd and r==1 else 0)
            if socket:
                tube('Alvéole',(pivot),(x,far-.00009,z),.00063,.00075,palette['steel'],
                     (0,1,0),bore=.00038,segments=12)
                tube('Fond alvéole',pivot,(x,far-.00030,z),.000375,.0002,
                     palette['electrical'],(0,1,0),segments=12)
            else:
                tube('Broche',pivot,(x,far-.0028,z),.00035,.0038,palette['pins'],(0,1,0),segments=12)
    for side in (-1,1):
        x = side*(width/2+.0037)
        tube('Entretoise' if socket else 'Vis moletée',pivot,(x,far-.004,0),
             .0020 if socket else .0024,.005 if socket else .012,palette['steel'],
             (0,1,0),bore=.0009 if socket else 0,segments=6 if socket else 16)
    return pivot


def power_plug(name,parent,location,angle,kind,p, socket=False):
    o = empty(name,parent,location,(0,0,angle))
    o['specification'] = kind
    shell,steel,dark=p['jacket'],p['steel'],p['electrical']
    if not socket:
        tube('Manchon secteur',o,(0,.006,0),.0047,.012,shell,(0,1,0))
        for i in range(5):
            tube('Nervure secteur',o,(0,.001+i*.002,0),.005,.0008,shell,(0,1,0))
    if kind == 'NEMA_5_15':
        box('Fiche secteur NEMA',(0,.019,0),(.025,.020,.0175),.003,shell,o)
        for x in (-.00635,.00635):
            box('Lame secteur',(x,.036,.0027),(.00155,.014,.0059),.00045,steel,o)
        tube('Terre',o,(0,.037,-.0065),.00235,.016,steel,(0,1,0))
    else:
        # Chamfered IEC outline, open mating shroud and pin wells.
        near, far = (.000,.004) if socket else (.023,.031)
        if not socket:
            box('Corps C13',(0,.017,0),(.025,.019,.017),.0027,shell,o)
        outline = [(-.011,-.006),(.011,-.006),(.011,.002),(.007,.006),(-.007,.006),(-.011,.002)]
        loops = [[(x*s,y,z*s) for x,z in outline] for y,s in
                 ((near,1),(far,1),(far,.79),(near,.79))]
        mesh('Carénage IEC',sum(loops,[]),ring_faces(6,4,False,True),dark,o)
        socket_face('Fond IEC',o,near+.0003,.017,.009,dark)
        for x,z in ((-.006,-.0015),(.006,-.0015),(0,.0032)):
            if socket:
                box('Broche IEC',(x,far-.0018,z),(.002,.004,.0011),.00016,steel,o)
            else:
                # Receptacle has separate lips and a dark recessed center.
                for sign in (-1,1):
                    box('Contact C13',(x,far-.002,z+sign*.0008),(.003,.004,.0005),.00012,steel,o)
    return o


def din(name,parent,location,angle,count,p):
    o=empty(name,parent,location,(0,0,angle))
    o['specification']='DIN 5 180°' if count==5 else 'Mini-DIN 6'
    radius=.0066 if count==5 else .00455
    reach=.034 if count==5 else .025
    shell=p['jacket']
    tube('Manchon DIN',o,(0,.004,0),radius*.59,.008,shell,(0,1,0),radius_end=radius*.85)
    tube('Corps de fiche DIN',o,(0,(reach-.008)/2+.004,0),radius*1.14,reach-.013,shell,(0,1,0))
    tube('Blindage DIN',o,(0,reach-.0055,0),radius,.010,p['steel'],(0,1,0),bore=radius-.00054)
    tube('Diélectrique DIN',o,(0,reach-.009,0),radius-.0006,.0025,p['electrical'],(0,1,0))
    if count==5:
        positions=[(radius*.67*cos(i*pi/4),radius*.67*sin(i*pi/4)) for i in range(5)]
    else:
        positions=[(x,z) for x,z in ((-.00155,-.0015),(.00155,-.0015),(-.0026,.0004),
                      (.0026,.0004),(-.0015,.0021),(.0015,.0021))]
    box('Détrompeur DIN',(0,reach-.003,-radius*.82),(.0016,.006,.0013),.0002,p['electrical'],o)
    for x,z in positions:
        tube('Broche DIN',o,(x,reach-.0057,z),.00047 if count==5 else .00029,
             .007,p['pins'],(0,1,0),segments=12)
    return o
