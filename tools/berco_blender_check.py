"""Contrôle du GLB FourTrax et du GLB séparé de souffleuse, en pose de liaison.
python berco_blender_check.py trx300fw-1994.glb [berco.glb --width 48]
Accepte aussi le ZIP original PATCH-026 comme premier argument.
Le contrôle concerne les repères, pas les collisions ni le moteur physique.
"""
import argparse
import json
import math
from pathlib import Path
import struct
import zipfile


def require(ok, why):
    if not ok:
        raise ValueError(why)


def close(value, target, label, tol=0.001):
    require(len(value) == len(target) and math.dist(value, target) <= tol,
            f"{label} = {value}, attendu {target} ± {tol}")


def load(path):
    if path.suffix.lower() == ".zip":
        with zipfile.ZipFile(path) as archive:
            data = archive.read("trx300fw-1994.glb")
    else:
        data = path.read_bytes()
    magic, version, size, length, kind = struct.unpack_from("<4sIII4s", data)
    require((magic, version, size, kind) == (b"glTF", 2, len(data), b"JSON"),
            f"En-tête GLB incorrect dans {path}")
    doc = json.loads(data[20:20 + length])
    nodes = doc["nodes"]
    parent = {}
    for i, node in enumerate(nodes):
        for c in node.get("children", []):
            require(c not in parent and 0 <= c < len(nodes), "Parent multiple ou enfant invalide")
            parent[c] = i
    roots = doc["scenes"][doc.get("scene", 0)]["nodes"]

    def node(name, owner, at=None, rigid=True):
        match = [i for i, n in enumerate(nodes) if n.get("name") == name]
        require(len(match) == 1, name + " absent ou en double")
        idx = match[0]
        item = nodes[idx]
        if owner is None:
            require(idx in roots and idx not in parent, name + " doit être racine")
        else:
            require(idx in parent and nodes[parent[idx]].get("name") == owner,
                    name + " doit être un enfant direct de " + owner)
        require("matrix" not in item, name + " doit utiliser TRS")
        if rigid:
            close(item.get("scale", [1]*3), [1]*3, name + " échelle", 1e-5)
            q = item.get("rotation", [0, 0, 0, 1])
            close([*q[:3], abs(q[3])], [0, 0, 0, 1], name + " rotation", 1e-5)
        pos = item.get("translation", [0, 0, 0])
        require(len(pos) == 3 and all(map(math.isfinite, pos)), name + " position invalide")
        if at is not None:
            close(pos, at, name)
        return pos
    return doc, node


def check_vehicle(path):
    _, node = load(path)
    node("TRX_ROOT", None, [0, 0, 0])
    node("TRX_CHASSIS", "TRX_ROOT", [0, 0, 0])
    node("TRX_PLOW_MOUNT", "TRX_CHASSIS", [0, .205, -.300])
    node("TRX_PLOW_LIFT", "TRX_PLOW_MOUNT", [0, 0, 0])
    node("TRX_PLOW_YAW", "TRX_PLOW_LIFT", [0, .007, -.982])
    node("TRX_PLOW_LIFT_EYE", "TRX_PLOW_LIFT", [0, .024, -.840])
    node("TRX_WINCH_HOOK", "TRX_PLOW_LIFT_EYE", [0, .038, 0])
    node("TRX_WINCH", "TRX_CHASSIS", [0, .405, -.840])
    node("TRX_WINCH_FAIRLEAD", "TRX_WINCH", [0, .034, -.150])
    node("TRX_WINCH_CABLE", "TRX_ROOT", [0, .439, -.990], rigid=False)
    print("OK : fixation PATCH-026, relevage, pivot de remplacement et ancrages du treuil")


def check_tool(path, width):
    doc, node = load(path)
    require(not any(n.get("name", "").startswith("TRX_") for n in doc["nodes"]),
            "La souffleuse réutilise la fixation du véhicule. Retirer les doublons TRX_")
    require(not doc.get("animations"), "Exporter le GLB runtime sans animation de démonstration")
    node("BRC_ROOT", None, [0, 0, 0])
    left = node("BRC_INTAKE_L", "BRC_ROOT")
    right = node("BRC_INTAKE_R", "BRC_ROOT")
    half = width * .0254 / 2
    require(left[2] < 0, "Entrée attendue en avant du point d'attache")
    close(left, [-half, -.212, left[2]], "Extrémité gauche")
    close(right, [half, -.212, left[2]], "Extrémité droite")
    a = node("BRC_AUGER_L", "BRC_ROOT")
    b = node("BRC_AUGER_R", "BRC_ROOT")
    require(a[0] < 0 < b[0], "Demi-tarières inversées")
    close(a[1:], b[1:], "Axe commun des tarières")
    fan = node("BRC_IMPELLER", "BRC_ROOT")
    require(fan[2] > a[2], "La turbine doit être derrière la tarière")
    node("BRC_GX390", "BRC_ROOT")
    node("BRC_OUTLET", "BRC_ROOT")
    v = node("BRC_OUTLET_AIM", "BRC_OUTLET")
    require(math.hypot(*v) > .01, "Repère de sortie trop court")
    close([x / math.hypot(*v) for x in v], [.5, math.sqrt(.5), -.5],
          "Direction glTF de la chute", .001)
    print(f"OK : {width} po, entrée {half*2:.4f} m, lèvre à {1.282-left[2]:.4f} m devant TRX_ROOT, chute 45°/45°")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("vehicle", type=Path)
    parser.add_argument("tool", type=Path, nargs="?")
    parser.add_argument("--width", type=int, choices=(44, 48), default=48)
    args = parser.parse_args()
    check_vehicle(args.vehicle)
    if args.tool:
        check_tool(args.tool, args.width)
