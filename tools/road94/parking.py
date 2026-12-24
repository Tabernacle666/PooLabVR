"""Bake light static display copies of the five original parked GLBs."""

from pathlib import Path
import sys
from collections import defaultdict
import numpy as np
import trimesh as tm

folder, target = map(Path, sys.argv[1:])
out = tm.Scene()
for index, (name, cell) in enumerate(
    [
        ("F190", 0.058),
        ("municipal", 0.055),
        ("trx300fw-1994", 0.028),
        ("atc250es-1985", 0.028),
        ("xl500r-1982", 0.024),
    ]
):
    scene = tm.load_scene(folder / (name + ".glb"), process=False)
    groups = defaultdict(list)
    print(name, scene.bounds, flush=True)
    center = scene.bounds.mean(0)
    center[1] = scene.bounds[0, 1]
    for node in scene.graph.nodes_geometry:
        matrix, key = scene.graph[node]
        geo = scene.geometry[key]
        mat = geo.visual.material
        rgb = mat.baseColorFactor
        if rgb is None:
            rgb = [160] * 3 + [255]
        if rgb[3] < 100:
            continue
        if name == "F190" and mat.name == "fleet":
            rgb = [246, 246, 241]
        pos = tm.transform_points(geo.vertices, matrix) - center
        groups[tuple(rgb[:3])].append((pos, geo.faces))
    for j, (rgb, group) in enumerate(groups.items()):
        v = np.concatenate([p for p, _ in group])
        ids = np.concatenate(
            [
                f + off
                for (_, f), off in zip(
                    group, np.cumsum([0] + [len(p) for p, _ in group])
                )
            ]
        )
        key = np.rint(v / cell).astype(np.int64) @ np.array(
            [1, 1 << 20, 1 << 40], np.int64
        )
        _, mapping, count = np.unique(key, return_inverse=True, return_counts=True)
        v = np.array([np.bincount(mapping, weights=a) / count for a in v.T]).T
        ids = mapping[ids]
        ids = ids[(ids != np.roll(ids, 1, axis=1)).all(axis=1)]
        if not len(ids):
            continue
        mesh = tm.Trimesh(v, ids, process=False)
        mesh.update_faces(mesh.unique_faces())
        mesh.update_faces(mesh.nondegenerate_faces(height=1e-6))
        if not len(mesh.faces):
            continue
        mesh.remove_unreferenced_vertices()
        # Opposite sheets can share a vertex after clustering. Give it
        # a real incident normal when averaging would cancel to zero.
        normals = mesh.vertex_normals.copy()
        zero = np.linalg.norm(normals, axis=1) < 0.1
        if zero.any():
            normals[zero] = mesh.face_normals[mesh.vertex_faces[zero, 0]]
            mesh.vertex_normals = normals
        assert np.min(np.linalg.norm(mesh.vertex_normals, axis=1)) > 0.9
        mat = tm.visual.material.PBRMaterial(
            baseColorFactor=[int(a) for a in rgb] + [255],
            metallicFactor=0.15,
            roughnessFactor=0.6,
            doubleSided=True,
        )
        mesh.visual = tm.visual.TextureVisuals(material=mat)
        out.add_geometry(mesh, node_name=f"park{index}_{j}")
target.write_bytes(tm.exchange.gltf.export_glb(out, include_normals=True))
