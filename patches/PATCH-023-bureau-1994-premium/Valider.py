"""Reimport every delivered GLB and verify it against its Blender catalogue."""
import json
from math import isfinite
from pathlib import Path
from struct import unpack
import sys

import bpy
from mathutils import Vector

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
from Moniteurs import CRT


def require(ok,message):
    if not ok:
        raise ValueError(message)


def glb_json(path):
    with path.open('rb') as stream:
        magic,version,size=unpack('<4sII',stream.read(12))
        require((magic,version,size)==(b'glTF',2,path.stat().st_size),'En-tête GLB')
        size,tag=unpack('<I4s',stream.read(8))
        require(tag==b'JSON','Chunk JSON GLB')
        return json.loads(stream.read(size))


def baked_triangles(data, meshes):
    return sum((data['accessors'][primitive['indices']]['count']
                if 'indices' in primitive else data['accessors'][primitive['attributes']['POSITION']]['count'])//3
               for mesh in meshes for primitive in mesh['primitives']
               if primitive.get('mode',4)==4)


def dimensions(meshes,root):
    inv=root.matrix_world.inverted()
    geometry=[(inv@o.matrix_world,v) for o in meshes for v in o.bound_box]
    vertices=[matrix@Vector(v) for matrix,v in geometry]
    # Mesh AABBs transformed through angled connector frames may be conservative.
    if not vertices:
        raise ValueError('Aucun maillage')
    return [[1000*min(v[i] for v in vertices),1000*max(v[i] for v in vertices)] for i in range(3)]


def surface_check(surface,crt):
    mesh=surface.data
    require(mesh.uv_layers.active,'UV manquants')
    mesh.calc_loop_triangles()
    local=mesh.uv_layers.active.data
    matched=0
    positions=[]
    for tri in mesh.loop_triangles:
        if tri.normal.dot(Vector((0,-1,0) if crt else (0,0,1)))<.67:
            continue
        for i in tri.loops:
            uv=local[i].uv
            vertex=mesh.vertices[mesh.loops[i].vertex_index].co
            positions.append((vertex,uv.copy()))
            matched+=1
    require(matched>24,'Orientation de surface')
    us=[uv.x for _,uv in positions]
    vs=[uv.y for _,uv in positions]
    # For the laminated surface, the top bevel leaves a small margin near the
    # top corners. Its side perimeter still covers the entire square UV domain.
    require(min(us)<.013 and max(us)>.987 and min(vs)<.013 and max(vs)>.987,'UV 0–1')
    for co,uv in positions:
        axis=co.z if crt else co.y
        require((abs(co.x)<.003 or (co.x>0)==(uv.x>.5))
                and (abs(axis)<.003 or (axis>0)==(uv.y>.5)),'Damier retourné')
    if crt:
        w=max(co.x for co,_ in positions)-min(co.x for co,_ in positions)
        h=max(co.z for co,_ in positions)-min(co.z for co,_ in positions)
        require(abs(w/h-4/3)<.008,'Dalle 4:3')
    else:
        require(surface.data.materials[0].node_tree and
                any(n.type=='TEX_IMAGE' and n.image for n in surface.data.materials[0].node_tree.nodes),
                'Texture du tapis embarquée')
    return len(mesh.loop_triangles)


def vent_check(model):
    if model not in CRT:
        return 0
    count,start,pitch,low,high=CRT[model]['vent']
    z=(low+high)/2000
    shell=next(o for o in bpy.context.scene.objects if o.name.startswith('Coque arrière'))
    openings=0
    for sign in (-1,1):
        direction=Vector((-sign,0,0))
        for index in range(1,count-1):
            y=(start+index*pitch)/1000
            through,deep,_,_=shell.ray_cast(Vector((sign*.312,y,z)),direction)
            solid,wall,_,_=shell.ray_cast(Vector((sign*.312,y+pitch/2000,z)),direction)
            if solid and (not through or abs(wall.x)-abs(deep.x)>.025):
                openings+=1
    require(openings>=2*(count-3),'Fentes latérales réellement ouvertes')
    return openings


def key_check(metadata):
    keys=metadata.get('touches',[])
    if not keys:
        return 0
    require(len(keys)==101 and len({key['make_set2'] for key in keys})==101,'101 codes distincts')
    bpy.context.view_layer.update()
    for key in keys:
        node=bpy.data.objects[key['node']]
        require(node.get('make_set2')==key['make_set2'],'Make Set 2')
        require(node.get('break_set2')==key['break_set2'],'Break Set 2')
        require(any(o.name.startswith('Capuchon ') for o in node.children),'Capuchon manquant')
        if key['legend']:
            require(any(child.name.startswith('Légende ') for child in node.children),'Légende orpheline')
    for i, key in enumerate(keys):
        ax,ay,_=key['point_pose_m']
        aw,ad,_=key['hitbox_locale_m']['dimensions']
        for other in keys[i+1:]:
            bx,by,_=other['point_pose_m']
            bw,bd,_=other['hitbox_locale_m']['dimensions']
            require(abs(ax-bx)+.00035 >= (aw+bw)/2 or abs(ay-by)+.00035 >= (ad+bd)/2,
                    'Chevauchement des touches '+key['node']+' / '+other['node'])
    a=bpy.data.objects['KEY_A']
    other=bpy.data.objects['KEY_S']
    legend=next(child for child in a.children if child.name.startswith('Légende '))
    start=legend.matrix_world.translation.copy()
    stationary=other.matrix_world.translation.copy()
    delta=a.matrix_local.to_3x3()@Vector((0,0,-a['course_m']))
    a.location+=delta
    bpy.context.view_layer.update()
    require(abs((start-legend.matrix_world.translation).length-a['course_m'])<1e-6,'Course et légende')
    require((stationary-other.matrix_world.translation).length<1e-7,'Une seule touche actionnée')
    a.location-=delta
    return len(keys)


def connection_checks(asset):
    pairs={
        'CRT':[('CABLE_VGA','FICHE_VGA_HD15','FICHE_VGA_COTE_CRT' if bpy.data.objects.get('VGA_IN') else 'VGA_OUT',.020),
               ('CABLE_SECTEUR','FICHE_NEMA_5_15','FICHE_IEC_C13',.011)],
        'Clavier':[('CABLE_CLAVIER','FICHE_DIN_5' if bpy.data.objects.get('FICHE_DIN_5') else 'FICHE_MINI_DIN_6',
                    'KEYBOARD_CABLE_OUT',.016)],
        'Souris':[('CABLE_SOURIS','FICHE_DB9' if bpy.data.objects.get('FICHE_DB9') else 'FICHE_MINI_DIN_6',
                   'MOUSE_CABLE_OUT',.011)],
        'Tapis':[],
    }[asset['famille']]
    for cable,plug,origin,tolerance in pairs:
        cable=bpy.data.objects[cable]
        end=bpy.data.objects[plug].matrix_world.translation
        start=bpy.data.objects[origin].matrix_world.translation
        require(cable.type=='MESH' and len(cable.data.polygons)>150,'Câble converti en maillage')
        vertices=[cable.matrix_world@vertex.co for vertex in cable.data.vertices]
        require(min((v-end).length for v in vertices)<.006,'Contact câble / fiche '+plug)
        require(min((v-start).length for v in vertices)<tolerance,'Contact câble / appareil '+str(origin))
        require(min(v.z for v in vertices)>-.001,'Gaîne sous le plan de pose')
    for name in asset.get('mouvements',[]):
        if not name.startswith('CLICK_'):
            continue
        pivot=bpy.data.objects[name]
        child=bpy.data.objects['CLICK_POINT_'+name[6:]]
        current=child.matrix_world.translation.copy()
        pivot.rotation_mode='XYZ'
        pivot.rotation_euler.x-=.04
        bpy.context.view_layer.update()
        require(.0005<(child.matrix_world.translation-current).length<.003,'Mouvement du bouton '+name)
    return len(pairs)


def check(path,metadata):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    gltf=glb_json(path)
    root_id=gltf['scenes'][gltf.get('scene',0)]['nodes']
    require(len(root_id)==1 and gltf['nodes'][root_id[0]]['name']==metadata['geometrie'],'Racine GLB unique')
    require(not gltf.get('extensionsRequired'),'Extensions obligatoires glTF')
    require(len(gltf.get('materials',[]))>=3,'Matériaux indépendants')
    require(all('NORMAL' in primitive.get('attributes',{}) for mesh in gltf['meshes']
                for primitive in mesh['primitives']),'Normales absentes dans le GLB')
    bpy.ops.import_scene.gltf(filepath=str(path))
    root=bpy.data.objects[metadata['geometrie']]
    require((root.matrix_world.translation).length<1e-6,'Origine du modèle')
    for name in metadata.get('repères',[])+metadata.get('surfaces',[]):
        require(bpy.data.objects.get(name),name)
    meshes=[obj for obj in bpy.context.scene.objects if obj.type=='MESH']
    for obj in meshes:
        require(obj.data.materials and obj.data.materials[0],obj.name+' sans matériau')
        require(all(isfinite(n) for vert in obj.data.vertices for n in vert.co),'Coordonnée non finie')
        require(all(isfinite(n) for poly in obj.data.polygons for n in poly.normal),'Normale non finie')
    bounds=dimensions(meshes,root)
    require(abs(bounds[2][0])<1.5,'Plan de pose au sol')
    for axis,(actual,want) in enumerate(zip(bounds,metadata['bornes_blender_avec_cables_mm_XYZ'])):
        require(abs(actual[0]-want[0])<6 and abs(actual[1]-want[1])<6,'Échelle axe '+str(axis))
    stored=baked_triangles(gltf,gltf['meshes'])
    triangles=baked_triangles(gltf,(gltf['meshes'][node['mesh']] for node in gltf['nodes'] if 'mesh' in node))
    imported=sum(len(obj.data.polygons) for obj in meshes)
    require(triangles==imported,f'Comptage glTF / Blender ({triangles} / {imported})')
    surfaces={name:surface_check(bpy.data.objects[name],name=='CRT_SCREEN') for name in metadata.get('surfaces',[])}
    if metadata['famille']=='CRT':
        display=bpy.data.objects['CRT_SCREEN']
        require(max((display.matrix_world@v.co).y for v in display.data.vertices)<-.18,'Façade au mauvais axe')
    return {
        'état':'réimporté et contrôlé',
        'triangles_glb':triangles,
        'triangles_glb_stockés':stored,
        'matériaux_glb':len(gltf['materials']),
        'surfaces_uv_triangles':surfaces,
        'touches_indépendantes':key_check(metadata),
        'liaisons_câblées':connection_checks(metadata),
        'fentes_latérales_testées':vent_check(metadata['geometrie']),
    }


def main():
    where=Path(sys.argv[sys.argv.index('--')+1]).resolve() if '--' in sys.argv else HERE
    file=where/'Catalogue.json'
    catalogue=json.loads(file.read_text(encoding='utf-8'))
    errors=[]
    for name,meta in catalogue['assets'].items():
        try:
            meta['validation']=check(where/meta['fichier'],meta)
            print(name,meta['validation'],flush=True)
        except Exception as exc:
            errors.append(name+' : '+str(exc))
            print('ÉCHEC',errors[-1],flush=True)
    if errors:
        raise RuntimeError('\n'.join(errors))
    file.write_text(json.dumps(catalogue,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')


if __name__=='__main__':
    main()
