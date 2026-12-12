# Asset-only readiness check for issue #244; does not launch the game.
$ErrorActionPreference = 'Stop'
$stage = Join-Path $PSScriptRoot 'StageVehicle.ps1'
$lamp = & $stage -Vehicle lamp
$shelter = & $stage -Vehicle shelter
$sidewalk = & $stage -Vehicle sidewalk
$street = & $stage -Vehicle street
$models = @($lamp.Model,$shelter.Model,$sidewalk.Model,$sidewalk.ExteriorCorner,$sidewalk.InteriorCorner,$street.Model)
foreach ($model in $models) {
    if (!(Test-Path -LiteralPath $model -PathType Leaf)) { throw "Missing urban model: $model" }
}
$verify = @'
import json, struct, sys
from pathlib import Path
registry = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))["sources"]
library = json.loads(Path(sys.argv[2]).read_text(encoding="utf-8"))["materials"]
for name in sys.argv[3:]:
    p = Path(name)
    if p.suffix == ".glb":
        b = p.read_bytes()
        magic, version, size, n, kind = struct.unpack_from("<4sIII4s", b)
        assert (magic, version, size, kind) == (b"glTF", 2, len(b), b"JSON"), p
        doc = json.loads(b[20:20+n])
    else:
        doc = json.loads(p.read_text(encoding="utf-8"))
    assert doc.get("meshes"), p
    for entry in doc.get("buffers", []) + doc.get("images", []):
        uri = entry.get("uri", "")
        if uri and not uri.startswith("data:"):
            dep = p.parent / uri
            assert dep.is_file() and dep.stat().st_size > 0, dep
    if p.suffix == ".gltf":
        slots = registry[p.name]["slots"]
        for mesh in doc["meshes"]:
            for primitive in mesh["primitives"]:
                slot = doc["materials"][primitive["material"]].get("name", "$default") if "material" in primitive else "$default"
                assert slot in slots and slots[slot] in library, (p.name, slot)
    print("OK", p.name, len(doc["meshes"]), "meshes")
'@
$repo = Split-Path -Parent $PSScriptRoot
& py -3 -c $verify (Join-Path $repo 'assets/materials/bindings.json') (Join-Path $repo 'assets/materials/library.json') @models
if ($LASTEXITCODE -ne 0) { throw 'Urban model verification failed' }
Write-Host 'Urban asset preflight OK. No runtime/VR validation performed.'
