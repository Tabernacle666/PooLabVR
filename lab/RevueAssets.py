"""Revue locale du catalogue dans Blender 4.3+."""
import argparse
import json
import math
from pathlib import Path
import subprocess
import sys
from zipfile import ZipFile

import bpy
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[1]
FPS = 30
PERIOD = 16 * FPS


def prepare_ford(cache):
    patch = ROOT / 'patches' / 'PATCH-019-f150-1994'
    digest = json.loads((patch / 'archive.json').read_text(encoding='utf-8'))['sha256']
    dest = cache / digest
    source = dest / 'f150-1994-chassis.glb'
    if not source.is_file():
        python = ['py', '-3'] if sys.platform == 'win32' else ['python3']
        subprocess.run([*python, str(patch / 'Reconstituer.py'), '--destination', str(dest)], check=True)
    return source


def asset_path(asset, cache):
    if asset == 'PATCH-019':
        return prepare_ford(cache)
    if asset == 'PATCH-015:trailer':
        package = ROOT / 'patches' / 'PATCH-015-spx-1994.zip'
        with ZipFile(package) as archive:
            member = archive.getinfo('trailer.glb')
            directory = cache / ('trailer-' + format(member.CRC, '08x'))
            path = directory / member.filename
            if not path.is_file():
                archive.extract(member, directory)
            return path
    return ROOT / asset


def import_asset(path, scene):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=str(path))
    bpy.context.view_layer.update()
    added = set(bpy.data.objects) - before
    meshes = [obj for obj in added if obj.type == 'MESH']
    if not meshes:
        raise ValueError(f'Aucun maillage dans {path}')
    bounds = [obj.matrix_world @ Vector(point) for obj in meshes for point in obj.bound_box]
    lo = Vector([min(p[i] for p in bounds) for i in range(3)])
    hi = Vector([max(p[i] for p in bounds) for i in range(3)])
    col = bpy.data.collections.new(path.stem)
    scene.collection.children.link(col)
    shift = Vector((-(hi.x+lo.x)/2, -(hi.y+lo.y)/2, -lo.z))
    pivot = bpy.data.objects.new(path.stem, None)
    col.objects.link(pivot)
    pivot.location = shift
    for obj in added:
        if obj.parent not in added:
            obj.parent = pivot
        for old in tuple(obj.users_collection):
            old.objects.unlink(obj)
        col.objects.link(obj)
    return col, max(2.0, math.hypot(hi.x-lo.x, hi.y-lo.y)*0.89), hi.z-lo.z


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--manifest', type=Path, default=ROOT / 'lab' / 'assets.json')
    parser.add_argument('--cache', type=Path, default=ROOT / 'build' / 'asset-review')
    args = parser.parse_args(sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else [])
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = 'METRIC'
    scene.render.fps = FPS
    inputs = json.loads(args.manifest.read_text(encoding='utf-8'))
    if not inputs:
        raise ValueError('La liste des assets est vide.')
    entries = []
    for asset in inputs:
        path = asset_path(asset, args.cache.resolve())
        entries.append(import_asset(path, scene))
    cam = bpy.data.objects.new('Tour des assets', bpy.data.cameras.new('Tour des assets'))
    scene.collection.objects.link(cam)
    cam.data.lens = 38
    scene.camera = cam
    scene.frame_start = 1
    scene.frame_end = len(entries)*PERIOD
    scene.sync_mode = 'FRAME_DROP'
    ground_mesh = bpy.data.meshes.new('Sol de revue')
    ground_mesh.from_pydata(
        [(-100, -100, 0), (100, -100, 0), (100, 100, 0), (-100, 100, 0)],
        [], [(0, 1, 2, 3)],
    )
    ground_mesh.update()
    ground = bpy.data.objects.new('Sol de revue', ground_mesh)
    scene.collection.objects.link(ground)
    ground.location.z = -.015
    for screen in bpy.data.screens:
        for area in screen.areas:
            if area.type == 'VIEW_3D':
                view = area.spaces.active
                view.region_3d.view_perspective = 'CAMERA'
                view.overlay.show_overlays = False
                view.shading.color_type = 'MATERIAL'
                view.shading.show_shadows = True

    shown = None

    def update(current, _depsgraph=None):
        nonlocal shown
        turn, offset = divmod(current.frame_current-1, PERIOD)
        index = turn % len(entries)
        collection, radius, height = entries[index]
        if index != shown:
            for other, _, _ in entries:
                other.hide_viewport = other != collection
                other.hide_render = other != collection
            print(f'asset_review tour={index+1}/{len(entries)} asset={collection.name}', flush=True)
            shown = index
        theta = math.tau * offset/PERIOD
        cam.location = (radius*math.cos(theta), radius*math.sin(theta), height*.52+radius*.20)
        cam.rotation_euler = (Vector((0,0,height*.46))-cam.location).to_track_quat('-Z','Y').to_euler()

    bpy.app.handlers.frame_change_pre.append(update)
    scene.frame_set(1)
    update(scene)
    if not bpy.app.background:
        def start_playback():
            for window in bpy.context.window_manager.windows:
                if window.scene != scene:
                    continue
                area = next((area for area in window.screen.areas if area.type == 'VIEW_3D'), None)
                if area is not None:
                    with bpy.context.temp_override(window=window, area=area):
                        if not window.screen.is_animation_playing:
                            bpy.ops.screen.animation_play()
                    return None
            return 0.1

        bpy.app.timers.register(start_playback, first_interval=0.1)


if __name__ == '__main__':
    main()
