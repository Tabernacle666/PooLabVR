"""Blender entry point. Build the master, GLBs, catalogue, validation and renders."""
import argparse
import json
from pathlib import Path
import sys

import bpy

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
import Atelier
from Atelier import empty, material
from Moniteurs import monitor
from Claviers import keyboard
from Peripheriques import mouse, mousepad

MODELS=[
    ('CRT','CRT14_Office_Classic',('Ivoire','Jauni')),
    ('CRT','CRT15_Office_Standard',('Creme','Beige')),
    ('CRT','CRT17_Office_Executive',('Ivoire',)),
    ('Clavier','Keyboard_101_Mech_DIN',('Blanc_Casse','Use')),
    ('Clavier','Keyboard_101_Mech_PS2',('Bicolore',)),
    ('Clavier','Keyboard_Compact_PS2',('Creme',)),
    ('Souris','Mouse_2Button_MSLike_Serie',('Ivoire_Gris',)),
    ('Souris','Mouse_2Button_Angular_Serie',('Beige',)),
    ('Souris','Mouse_3Button_PS2',('Gris_Perle',)),
    ('Tapis','Mousepad_Rect_Soft',('Gris','Bleu','Sylve')),
    ('Tapis','Mousepad_Square_Firm',('Gris','Bleu','Sylve')),
]

ABS={
    'Ivoire':(.72,.65,.525),'Jauni':(.65,.51,.31),'Creme':(.73,.668,.545),'Beige':(.57,.475,.342),
    'Blanc_Casse':(.68,.638,.548),'Use':(.645,.568,.429),'Bicolore':(.635,.595,.516),
    'Ivoire_Gris':(.75,.708,.607),'Gris_Perle':(.52,.55,.54),
    'Gris':(.23,.26,.28),'Bleu':(.17,.28,.37),'Sylve':(.14,.27,.235),
}


def create_palette(model,variant,family):
    def m(name,color,r=.35,metal=0,g=0,o=0):
        return material(model+'_'+variant+' • '+name,color,r,metal,g,o)

    color=ABS[variant]
    warm=.34 if variant in ('Jauni','Use','Beige') else .16
    if family=='Tapis':
        rubber=m('Dessous antidérapant',(.026,.029,.028),.78,g=.22)
        edge=m('Tranche de mousse' if model.endswith('Soft') else 'Tranche stratifiée',
               (.037,.042,.043) if model.endswith('Soft') else (.022,.027,.026),.79,g=.32)
        surface=m('MOUSEPAD_SURFACE',color,.86 if model.endswith('Soft') else .38,g=.30)
        return dict(rubber=rubber,edge=edge,surface=surface)
    p={
        'front':m('Coque avant / supérieure ABS',color,.34,g=.22,o=warm),
        'back':m('Coque arrière / inférieure ABS',tuple(c*.88 for c in color),.40,g=.25,o=warm),
        'base':m('Socle ABS',tuple(c*.93 for c in color),.37,g=.21,o=warm),
        'trim':m('Inserts ABS',tuple(c*.70 for c in color),.48,g=.19,o=.16),
        'jacket':m('Gaînes PVC',(.069,.064,.055) if family=='CRT' else (.188,.172,.142),.55,g=.23),
        'rubber':m('Caoutchouc',(.032,.036,.033),.74,g=.34),
        'ink':m('Légende graphite',(.026,.032,.029),.55),
        'light_ink':m('Légende claire',(.58,.54,.41),.64),
        'shadow':m('Joints et logements',(.088,.081,.062),.62),
        'shield':m('Blindage interne ombré',(.071,.072,.067),.65,.37),
        'steel':m('Acier nickelé',(.42,.43,.41),.28,.77),
        'pins':m('Contacts laiton',(.59,.40,.19),.25,.68),
        'electrical':m('Isolant noir',(.019,.023,.021),.53),
        'paper':m('Étiquettes originales',(.61,.56,.438),.62),
        'blue':m('Bleu HD15',(.032,.093,.27),.33,g=.18),
        'led':m('Voyants vert diffuseur',(.104,.28,.057),.25),
        'off_led':m('Voyants au repos',(.108,.127,.068),.40),
    }
    p['buttons']=m('Commandes ABS',(.36,.383,.366) if family=='Souris' else
                   tuple(c*.76 for c in color),.37,g=.16)
    if family=='CRT':
        p['screen']=m('CRT_SCREEN',(.046,.056,.057),.19)
        p['screen'].node_tree.nodes.get('Principled BSDF').inputs['Coat Weight'].default_value=.29
        p['screen'].node_tree.nodes.get('Principled BSDF').inputs['Coat Roughness'].default_value=.21
        p['screen']['affectation']='Sortie vidéo 4:3 avec UV VGA_4x3'
    if family=='Clavier':
        p['caps']=m('Touches alpha',(.783,.740,.650) if variant!='Use' else (.733,.668,.521),.39,g=.20,o=.15)
        p['mod']=m('Touches de fonction',(.476,.46,.408),.37,g=.20,o=.14)
        p['polish']=m('Touches polies par frappe',(.652,.583,.447),.23,g=.09)
        p['spare']=m('Touches de remplacement',(.768,.734,.651),.48,g=.25)
        p['faded']=m('Encre éclaircie par frappe',(.252,.228,.179),.49)
    if family=='Souris':
        p['rubber_ball']=m('Bille caoutchoutée',(.054,.063,.064),.54,g=.44)
        p['skate']=m('Patins de glisse',(.263,.286,.273),.29)
    return p


def canonical(name):
    name,sep,suffix=name.rpartition('.')
    return name if sep and suffix.isdigit() else (name+sep+suffix if sep else suffix)


def cable_piece(obj):
    while obj:
        # The rack and trailing cables do not define cabinet dimensions.
        if obj.name.startswith(('CABLE_','FICHE_','EMBASE_','VGA_IN','VGA_OUT','AC_IN','TRACKBALL')):
            return True
        obj=obj.parent
    return False


def measures(objects,root):
    deps=bpy.context.evaluated_depsgraph_get()
    triangles,ext={},[]
    cabinet=[]
    inv=root.matrix_world.inverted()
    for obj in objects:
        if obj.type not in ('MESH','CURVE'):
            continue
        ev=obj.evaluated_get(deps)
        data=ev.to_mesh()
        if data is None:
            continue
        data.calc_loop_triangles()
        triangles[obj.name]=len(data.loop_triangles)
        matrix=inv@ev.matrix_world
        coords=[matrix@v.co for v in data.vertices]
        ext.extend(coords)
        if not cable_piece(obj):
            cabinet.extend(coords)
        ev.to_mesh_clear()
    def bounds(points):
        limits=[(min(v[i] for v in points),max(v[i] for v in points)) for i in range(3)]
        return [[round(value*1000,4) for value in pair] for pair in limits]
    b=bounds(cabinet)
    return sum(triangles.values()),b,bounds(ext)


def prepare(args):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene=bpy.context.scene
    scene.unit_settings.system='METRIC'
    scene.unit_settings.length_unit='METERS'
    scene.unit_settings.scale_length=1
    folders=bpy.data.collections.new('BUREAU 1994 PREMIUM')
    scene.collection.children.link(folders)
    lib={}
    excluded=[]
    destination=args.out/'GLB'
    destination.mkdir(parents=True,exist_ok=True)
    functions={'CRT':monitor,'Clavier':keyboard,'Souris':mouse,'Tapis':mousepad}
    for family,model,variants in MODELS:
        for variant in variants:
            asset=model+'_'+variant
            collection=bpy.data.collections.new(asset)
            folders.children.link(collection)
            Atelier.COLLECTION=collection
            root=empty(model)
            root['variante']=variant
            root['unite']='metre'
            root['facade_blender']='-Y'
            palette=create_palette(model,variant,family)
            params=(variant,) if family=='Tapis' else (variant=='Use',) if family=='Clavier' else ()
            entry=functions[family](model,root,palette,*params)
            objects=list(collection.objects)
            bpy.context.view_layer.update()
            count,cabinet,all_bounds=measures(objects,root)
            actions=entry.get('mouvements',[])
            entry['dimensions_corps_mm_LHP']=[round(cabinet[i][1]-cabinet[i][0],4) for i in (0,2,1)]
            entry['bornes_blender_avec_cables_mm_XYZ']=all_bounds
            entry['triangles_blender_evalues']=count
            entry['famille']=family
            entry['geometrie']=model
            entry['variante']=variant
            entry['fichier']='GLB/'+asset+'.glb'
            entry['materiaux_recolorables']=sorted({m.name for o in objects if o.type in ('MESH','CURVE')
                                                     for m in o.data.materials if m})
            entry['validation']={}
            if len(entry.get('touches',[])) not in (0,101):
                raise RuntimeError(asset+' doit avoir 101 touches physiques')
            for name in entry.get('repères',[])+actions+entry.get('surfaces',[]):
                if bpy.data.objects.get(name) not in objects:
                    raise RuntimeError(asset+': nœud manquant '+name)
            entry['poses_des_repères_blender_m']={}
            root_inverse=root.matrix_world.inverted()
            for name in entry.get('repères',[]):
                marker=bpy.data.objects[name]
                pose=root_inverse @ marker.matrix_world
                entry['poses_des_repères_blender_m'][name]={
                    'position_XYZ':[round(v,7) for v in pose.translation],
                    'rotation_quaternion_WXYZ':[round(v,7) for v in pose.to_quaternion()],
                    'adaptation':{k:marker[k] for k in ('action','clic_degres','course_bouton_m')
                                  if k in marker},
                }
            bpy.ops.object.select_all(action='DESELECT')
            for obj in objects:
                obj.select_set(True)
            bpy.context.view_layer.objects.active=root
            LOG.export(destination/(asset+'.glb'))
            for obj in objects:
                obj['nom_export']=obj.name
                obj.name=asset+' / '+obj.name
            root.name=asset
            layer=bpy.context.view_layer.layer_collection.children[folders.name].children[asset]
            layer.exclude=True
            excluded.append(layer)
            root.asset_mark()
            root.asset_data.description=entry['reference']
            lib[asset]=entry
    for layer in excluded:
        layer.exclude=False
    return scene,lib


class LOG:
    @staticmethod
    def export(path):
        bpy.ops.export_scene.gltf(filepath=str(path),check_existing=False,export_format='GLB',
          use_selection=True,export_yup=True,export_extras=True,export_animations=False,
          export_cameras=False,export_lights=False,export_apply=True,
          export_normals=True,export_texcoords=True,export_materials='EXPORT')


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--out',type=Path,default=HERE)
    parser.add_argument('--sans-rendus',action='store_true')
    parser.add_argument('--rendus-seuls',action='store_true')
    parser.add_argument('--brouillon',action='store_true')
    cli=sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else []
    args=parser.parse_args(cli)
    args.out=args.out.resolve()
    args.out.mkdir(parents=True,exist_ok=True)
    from Rendus import stage, render
    master=args.out/'Bureau-1994-Premium.blend'
    if not args.rendus_seuls:
        scene,catalogue=prepare(args)
        stage(scene)
        bpy.context.preferences.filepaths.save_version=0
        bpy.ops.wm.save_as_mainfile(filepath=str(master),compress=True)
        (args.out/'Catalogue.json').write_text(json.dumps({
            'schema':1,'unite':'metre','origine':'plan de pose','blender':{'avant':'-Y','haut':'+Z'},
            'gltf':{'avant':'+Z','haut':'+Y'},
            'validation':'Voir Valider.py et Lisez-moi.md pour les contrôles et limites.',
            'assets':catalogue,
        },ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
    if not args.sans_rendus:
        bpy.ops.wm.open_mainfile(filepath=str(master))
        render(args.out,args.brouillon)


if __name__=='__main__':
    main()
