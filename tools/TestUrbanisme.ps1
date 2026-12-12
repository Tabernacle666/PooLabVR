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
for name in sys.argv[1:]:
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
    print("OK", p.name, len(doc["meshes"]), "meshes")
'@
& py -3 -c $verify @models
if ($LASTEXITCODE -ne 0) { throw 'Urban model verification failed' }
Write-Host 'Urban asset preflight OK. No runtime/VR validation performed.'
