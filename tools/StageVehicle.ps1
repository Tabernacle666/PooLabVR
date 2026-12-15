# Stage the selected GLB and any rig metadata for the lab or BETA session.
param([Parameter(Mandatory=$true)][ValidateSet('bike','bigred','truck','lamp','hydrant','shelter','shed','street','book','rockstar','bookcase','sofa')][string]$Vehicle)
$ErrorActionPreference = 'Stop'

$repo = Split-Path -Parent $PSScriptRoot
$package = switch ($Vehicle) {
    'street' { @{Archive='PATCH-020-rue-1994.zip';Model='voirie-surfaces.glb'} }
    'lamp' { @{Archive='PATCH-003-lampadaire.zip';Model='lampadaire_ambre01.glb'} }
    'hydrant' { @{Archive='PATCH-002-borne-fontaine.zip';Model='borne_fontaine_rouge01.glb'} }
    'shelter' { @{Archive='PATCH-010-banlieue-montreal.zip';Model='kit/abribus_montreal_patine.gltf'} }
    'shed' { @{Archive='PATCH-016-cabanon-1994.zip';Model='cabanon-assemble.glb'} }
    'bike' { @{Archive='PATCH-013-xl500r-1982.zip';Model='xl500r-1982.glb';Rig='xl500r-1982-rig.json'} }
    'bigred' { @{Archive='PATCH-014-atc250es-1985.zip';Model='atc250es-1985.glb';Rig='atc250es-1985-rig.json'} }
    'book' { @{Archive='PATCH-021-fables-1668';Model='Fables-1668.glb'} }
    'bookcase' { @{Archive='PATCH-011-bibliotheque.zip';Model='kit/bibliotheque_vide.gltf'} }
    'sofa' { @{Archive='PATCH-006-causeuse-neuf.zip';Model='causeuse_neuf.glb'} }
    'rockstar' { @{Archive='PATCH-022-rockstar-1994.zip';Model='rockstar-1994.glb'} }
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
$hashSource = if ($Vehicle -in @('truck','book')) { Join-Path $archive 'archive.json' } else { $archive }
$hash = (Get-FileHash -LiteralPath $hashSource -Algorithm SHA256).Hash.ToLowerInvariant()
$destination = Join-Path $cache ("$Vehicle-" + $hash)
$files = @($package.Model)
if ($package.Rig) { $files += $package.Rig }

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
        if ($Vehicle -in @('truck','book')) {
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

with ZipFile(sys.argv[1]) as archive:
    destination = sys.argv[2]
    for name in sys.argv[3:]:
        path = extract(archive, name, destination)
        if path.suffix == '.gltf':
            document = json.loads(path.read_text(encoding='utf-8'))
            for entry in document.get('buffers', []) + document.get('images', []):
                uri = entry.get('uri', '')
                if uri and not uri.startswith('data:'):
                    extract(archive, str(PurePosixPath(name).parent / uri), destination)
        elif name == 'cabanon-assemble.glb':
            pose_shed(path)
'@
            & py -3 -c $extract $archive $temporary @files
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
$print = $null
$printCatalog = $null
if ($Vehicle -eq 'book') {
    $catalogPath = Join-Path $archive 'Library-Catalog.json'
    $recipes = @('Fables-Print.json')
    if (Test-Path -LiteralPath $catalogPath -PathType Leaf) {
        $catalog = Get-Content -LiteralPath $catalogPath -Raw -Encoding UTF8 | ConvertFrom-Json
        if ($catalog.format -ne 'oasis-library-1' -or !$catalog.recipes -or $catalog.recipes[0] -ne 'Fables-Print.json') {
            throw 'Invalid library catalogue'
        }
        $recipes = @($catalog.recipes)
    } elseif (Test-Path -LiteralPath (Join-Path $archive 'Perrault-Print.json') -PathType Leaf) {
        $recipes += 'Perrault-Print.json'
    }
    $composer = Join-Path $PSScriptRoot 'ComposeBookPrint.ps1'
    $composerHash = (Get-FileHash -LiteralPath $composer -Algorithm SHA256).Hash.ToLowerInvariant()
    $artStager = Join-Path $PSScriptRoot 'StageBookIllustrations.py'
    $paths = New-Object 'System.Collections.Generic.List[string]'
    $seen = @{}
    foreach ($recipe in $recipes) {
        if ($recipe -notmatch '^[A-Za-z0-9-]+-Print\.json$' -or $seen.ContainsKey($recipe)) { throw "Invalid or repeated recipe $recipe" }
        $seen[$recipe] = $true
        $source = Join-Path $archive $recipe
        if (!(Test-Path -LiteralPath $source -PathType Leaf)) {
            if ($recipes.Count -eq 1 -and !(Test-Path -LiteralPath $catalogPath)) { break }
            throw "Missing book recipe $recipe"
        }
        $sourceHash = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash.ToLowerInvariant()
        $printCache = Join-Path $cache ('bookprint-' + $hash.Substring(0,16) + '-' + $sourceHash.Substring(0,16) + '-' + $composerHash.Substring(0,16))
        $artFolder = & py -3 $artStager $source $cache
        if ($LASTEXITCODE -ne 0) { throw "Illustration staging failed: $recipe" }
        $composed = & $composer -Source $source -Model (Join-Path $destination $files[0]) -Destination $printCache -IllustrationFolder ([string]$artFolder)
        $paths.Add([IO.Path]::GetFullPath([string]$composed))
    }
    if ($paths.Count) {
        $print = $paths[0]
        # File transport avoids the Windows environment variable length
        # limit when the collection expands. Each path is a UTF-8 line.
        $printCatalog = Join-Path $cache ('book-library-' + [guid]::NewGuid().ToString('N') + '.txt')
        [IO.File]::WriteAllLines($printCatalog,$paths.ToArray(),[Text.UTF8Encoding]::new($false))
    }
}
Write-Host "[OASIS LAB] $Vehicle pret dans $destination"
[pscustomobject]@{
    Model = Join-Path $destination $files[0]
    Print = $print
    PrintCatalog = $printCatalog
    Rig = if ($files.Count -gt 1) { Join-Path $destination $files[1] }
}
