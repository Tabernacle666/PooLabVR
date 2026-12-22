# Stage the selected GLB and any rig metadata for the lab or BETA session.
param([Parameter(Mandatory=$true)][ValidateSet('aventure','f190','gt94','berco48','spx','bike','bigred','fourtrax','municipal','truck','lamp','hydrant','shelter','shed','street','book','rockstar','regard','regard-cadre','library','bench','mailbox','bin')][string]$Vehicle)
$ErrorActionPreference = 'Stop'

$repo = Split-Path -Parent $PSScriptRoot
$package = switch ($Vehicle) {
    'aventure' { @{Archive='Aventure90';Model='Aventure90.glb'} }
    'municipal' { @{Archive='Municipal-1992.zip';Model='municipal.glb'} }
    'spx' { @{Archive='PATCH-015-spx-1994.zip';Model='spx.glb'} }
    'street' { @{Archive='PATCH-020-rue-1994.zip';Model='voirie-surfaces.glb'} }
    'lamp' { @{Archive='PATCH-003-lampadaire.zip';Model='lampadaire_ambre01.glb'} }
    'hydrant' { @{Archive='PATCH-002-borne-fontaine.zip';Model='borne_fontaine_rouge01.glb'} }
    'shelter' { @{Archive='PATCH-010-banlieue-montreal.zip';Model='kit/abribus_montreal_patine.gltf'} }
    'shed' { @{Archive='PATCH-016-cabanon-1994.zip';Model='cabanon-assemble.glb'} }
    'f190' { @{Archive='PATCH-026-F-Series-1994';Model='F190.glb'} }
    'gt94' { @{Archive='GT94.zip';Model='GT94.glb'} }
    'bike' { @{Archive='PATCH-013-xl500r-1982.zip';Model='xl500r-1982.glb';Rig='xl500r-1982-rig.json'} }
    'berco48' { @{Archive='BERCO-48-GX390.zip';Model='berco48.glb'} }
    'fourtrax' { @{Archive='PATCH-026-trx300fw-1994.zip';Model='trx300fw-1994.glb';Rig='trx300fw-1994-rig.json'} }
    'bigred' { @{Archive='PATCH-014-atc250es-1985.zip';Model='atc250es-1985.glb';Rig='atc250es-1985-rig.json'} }
    'book' { @{Archive='PATCH-021-fables-1668';Model='Fables-1668.glb'} }
    'rockstar' { @{Archive='PATCH-022-rockstar-1994.zip';Model='rockstar-1994.glb'} }
    'regard' { @{Archive='PATCH-007-regards.zip';Model='tampon_plein.glb'} }
    'regard-cadre' { @{Archive='PATCH-007-regards.zip';Model='cadre_commun_810.glb'} }
    'library' { @{Archive='PATCH-011-bibliotheque.zip';Model='kit/bibliotheque_clairsemee.gltf'} }
    'bench' { @{Archive='PATCH-010-banlieue-montreal.zip';Model='kit/banc_parc_fer_forge_patine.gltf'} }
    'mailbox' { @{Archive='PATCH-010-banlieue-montreal.zip';Model='kit/boite_postale_communautaire_patine.gltf'} }
    'bin' { @{Archive='PATCH-010-banlieue-montreal.zip';Model='kit/corbeille_verte_cerceaux_patine.gltf'} }
    'truck' { @{Archive='PATCH-019-f150-1994';Model='f150-1994-chassis.glb';Rig='f150-1994-rig.json'} }
}
$relative = 'patches/' + $package.Archive
$archive = Join-Path $repo $relative
# Keep sparse inputs out of the worktree. Use a verified binary export in
# the local build cache; ordinary complete checkouts still use their local edits.
$cache = Join-Path $repo 'build\vehicle-lab'
$tracked = @(& git -C $repo ls-files -t -- $relative)
if ($LASTEXITCODE -ne 0) { throw "Cannot inventory runtime package: $relative" }
if (($tracked | Where-Object { $_.StartsWith('S ') }) -or !(Test-Path -LiteralPath $archive)) {
    $archive = & py -3 (Join-Path $PSScriptRoot 'MaterializeRuntimePackage.py') $repo $relative $cache
    if ($LASTEXITCODE -ne 0 -or !$archive) { throw "Cannot materialize runtime package: $relative" }
    $archive = $archive.Trim()
}
$hashSource = if ($Vehicle -in @('truck','book','aventure','f190')) { Join-Path $archive 'archive.json' } else { $archive }
$hash = (Get-FileHash -LiteralPath $hashSource -Algorithm SHA256).Hash.ToLowerInvariant()
$destination = Join-Path $cache ("$Vehicle-" + $hash)
$files = @($package.Model)
if ($package.Rig) { $files += $package.Rig }
if ($package.Extra) { $files += $package.Extra }
# Version only the extracted glTF packages; old cached JSON may contain escapes.
if ($files | Where-Object { $_ -like '*.gltf' }) { $destination += '-utf8-v1' }

if ($Vehicle -eq 'f190' -and (Test-Path -LiteralPath $destination -PathType Container)) {
    $expected = (Get-Content -LiteralPath $hashSource -Raw | ConvertFrom-Json).files.'F190.glb'
    $cached = Join-Path $destination $package.Model
    if (!(Test-Path -LiteralPath $cached -PathType Leaf) -or (Get-FileHash -LiteralPath $cached -Algorithm SHA256).Hash -ine $expected) {
        $destination += '-' + [guid]::NewGuid().ToString('N')
    }
}

if ($Vehicle -eq 'book' -and (Test-Path -LiteralPath $destination -PathType Container)) {
    $expected = (Get-Content -LiteralPath $hashSource -Raw | ConvertFrom-Json).sha256
    $cachedBook = Join-Path $destination $package.Model
    if (!(Test-Path -LiteralPath $cachedBook -PathType Leaf) -or
        (Get-FileHash -LiteralPath $cachedBook -Algorithm SHA256).Hash -ine $expected) {
        Write-Host '[OASIS LAB] Cache du livre invalide, reconstruction.'
        $destination += '-' + [guid]::NewGuid().ToString('N')
    }
}

if (!(Test-Path -LiteralPath $destination -PathType Container)) {
    $temporary = Join-Path $cache ([guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $temporary -Force | Out-Null
    try {
        if ($Vehicle -eq 'f190') {
            & py -3 (Join-Path $PSScriptRoot 'StageF190.py') $archive $temporary
            if ($LASTEXITCODE -ne 0) { throw "Extraction F190 impossible : $archive" }
        } elseif ($Vehicle -in @('truck','book','aventure')) {
            $unpacked = Join-Path $temporary 'unpacked'
            & py -3 (Join-Path $archive 'Reconstituer.py') --destination $unpacked | Out-Host
            if ($LASTEXITCODE -ne 0) { throw "Extraction impossible : $archive" }
            foreach ($file in $files) {
                Move-Item -LiteralPath (Join-Path $unpacked $file) -Destination $temporary
            }
            Remove-Item -LiteralPath $unpacked -Recurse -Force
        } else {
            # Python zipfile also handles ZIP LZMA used by the asset catalogue.
            $extract = @'
import json
import math
import struct
import sys
from pathlib import Path, PurePosixPath
from zipfile import ZipFile

def extract(archive, name, destination):
    if archive.getinfo(name).file_size == 0:
        raise ValueError('Empty asset: ' + name)
    return Path(archive.extract(name, destination))

def pose_shed(path):
    # Preserve the source package. Bake the display pose with the door open
    # so the yard can show the assembled tools as a rigid asset.
    raw = path.read_bytes()
    magic, version, size, json_size, chunk = struct.unpack_from('<4sIII4s', raw)
    if (magic, version, size, chunk) != (b'glTF', 2, len(raw), b'JSON'):
        raise ValueError('Invalid shed GLB header')
    end = 20 + json_size
    document = json.loads(raw[20:end])
    door = next(node for node in document['nodes'] if node.get('name') == 'CABANON_DOOR')
    # The shed door faces local -Z and rotates outward around the left hinge.
    half_angle = math.radians(95) / 2
    door['rotation'] = [0., math.sin(half_angle), 0., math.cos(half_angle)]
    del document['animations']
    baked = json.dumps(document, separators=(',', ':')).encode('utf-8')
    baked += b' ' * (-len(baked) % 4)
    header = struct.pack('<4sIII4s', magic, version, 20 + len(baked) + len(raw) - end,
                         len(baked), chunk)
    path.write_bytes(header + baked + raw[end:])

if sys.argv[1].endswith('.tar.xz'):
    import tarfile
    with tarfile.open(sys.argv[1], 'r:xz') as pack:
        for name in sys.argv[3:]:
            entry=next(e for e in pack if e.isfile() and e.name in (name, './'+name))
            (Path(sys.argv[2])/name).write_bytes(pack.extractfile(entry).read())
    sys.exit(0)
with ZipFile(sys.argv[1]) as archive:
    destination = sys.argv[2]
    for name in sys.argv[3:]:
        path = extract(archive, name, destination)
        if path.suffix == '.gltf':
            document = json.loads(path.read_text(encoding='utf-8'))
            # cgltf 1.15 copies JSON strings without decoding Unicode escapes.
            # Preserve the document and all binary/texture dependencies verbatim.
            path.write_bytes(json.dumps(document, ensure_ascii=False, separators=(',', ':'), allow_nan=False).encode('utf-8'))
            for entry in document.get('buffers', []) + document.get('images', []):
                uri = entry.get('uri', '')
                if uri and not uri.startswith('data:'):
                    extract(archive, str(PurePosixPath(name).parent / uri), destination)
        elif name == 'cabanon-assemble.glb':
            pose_shed(path)
'@
            # Pass Python source via stdin, not Windows PowerShell's native -c quoting.
            $extract | & py -3 - $archive $temporary @files
            if ($LASTEXITCODE -ne 0) { throw "Extraction impossible : $archive" }
        }
        try { [IO.Directory]::Move($temporary, $destination) }
        catch [IO.IOException] {
            if (!(Test-Path -LiteralPath $destination -PathType Container)) { throw }
        }
    } finally {
        if (Test-Path -LiteralPath $temporary) {
            Remove-Item -LiteralPath $temporary -Recurse -Force
        }
    }
}

foreach ($file in $files) {
    if (!(Test-Path -LiteralPath (Join-Path $destination $file) -PathType Leaf)) {
        throw "Cache vehicule incomplet : $destination"
    }
}
Write-Host "[OASIS LAB] $Vehicle pret dans $destination"
# Resolve optional values before the object literal (Windows PowerShell 5.1).
$rigPath = $null
if ($package.Rig) { $rigPath = Join-Path $destination $package.Rig }
[pscustomobject]@{
    Model = (Join-Path $destination $files[0])
    Rig = $rigPath
}
