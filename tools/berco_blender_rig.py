"""Repères uniquement. Blender 4.3+, une scène séparée par largeur.
blender -b --factory-startup --python-exit-code 1 -P berco_blender_rig.py -- --out ./rig
La racine locale sera placée au pivot TRX_PLOW_YAW dans le jeu.
Toutes les longueurs sont en mètres. Les hauteurs sont relatives au sol.
Les coordonnées de travail sont provisoires sauf la fixation, les largeurs et la direction.
"""
import argparse
import math
from pathlib import Path
import sys
import bpy


def options():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--out", type=Path, required=True)
    p.add_argument("--width", type=int, choices=[44, 48], help="Par défaut, générer les deux variantes")
    p.add_argument("--depth", type=float, default=.65, help="Distance horizontale du pivot à la lèvre")
    p.add_argument("--auger-height", type=float, default=.22)
    p.add_argument("--fan-height", type=float, default=.235)
    p.add_argument("--engine-height", type=float, default=.47)
    p.add_argument("--outlet-height", type=float, default=.90)
    p.add_argument("--blend-only", action="store_true")
    a = p.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else [])
    if not bpy.app.background:
        p.error("Utiliser Blender en arrière-plan avec -b")
    if not all(math.isfinite(x) and x > 0 for x in
               (a.depth, a.auger_height, a.fan_height, a.engine_height, a.outlet_height)):
        p.error("Paramètres de longueur invalides")
    a.out = a.out.resolve()
    a.out.mkdir(parents=True, exist_ok=True)
    return a


def build(a, width):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 1.0

    def marker(name, local, parent=None):
        obj = bpy.data.objects.new("BRC_" + name, None)
        scene.collection.objects.link(obj)
        obj.parent = parent
        obj.location = local
        obj.empty_display_type = "PLAIN_AXES"
        obj.empty_display_size = .045
        obj.show_name = True
        return obj

    root = marker("ROOT", (0, 0, 0))
    root["interface"] = "TRX_PLOW_LIFT / TRX_PLOW_YAW neutral"
    root["width_in"] = width
    root["markers_only"] = True
    root["provisional_geometry"] = True
    # Blender X droite, Y avant, Z haut. Pivot au-dessus du sol de 212 mm.
    half = width * .0254 / 2
    for side, sign in (("L", -1), ("R", 1)):
        marker("INTAKE_" + side, (sign * half, a.depth, -.212), root)
        marker("AUGER_" + side, (sign * half / 2, .74*a.depth, a.auger_height-.212), root)
    fan = marker("IMPELLER", (0, .35*a.depth, a.fan_height-.212), root)
    if width == 48:
        fan["reference_diameter_m"] = .381
        fan["reference_blades"] = 4
    marker("GX390", (0, .08*a.depth, a.engine_height-.212), root)
    outlet = marker("OUTLET", (.10, .45*a.depth, a.outlet_height-.212), root)
    marker("OUTLET_AIM", (.05, .05, .10*math.sqrt(.5)), outlet)
    bpy.context.view_layer.update()
    base = a.out / f"berco-{width}-markers"
    bpy.ops.wm.save_as_mainfile(filepath=str(base.with_suffix(".blend")))
    if not a.blend_only:
        status = bpy.ops.export_scene.gltf(filepath=str(base.with_suffix(".glb")),
            export_format="GLB", export_yup=True, export_extras=True, export_animations=False)
        if "FINISHED" not in status:
            raise RuntimeError("Échec d'export GLB")
    print(f"{base} : {len(scene.objects)} repères, {len(bpy.data.meshes)} maillage")


if __name__ == "__main__":
    args = options()
    for variant in ([args.width] if args.width else [44, 48]):
        build(args, variant)
