# Stage the exported XL500R files used by the OASIS vehicle session.
param([switch]$PrepareOnly)
$ErrorActionPreference = 'Stop'

$repo = Split-Path -Parent $PSScriptRoot
$archive = Join-Path $repo 'patches\PATCH-013-xl500r-1982.zip'
$cache = Join-Path $repo 'build\vehicle-lab'
$hash = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant()
$destination = Join-Path $cache ("bike-" + $hash)
$files = @('xl500r-1982.glb', 'xl500r-1982-rig.json')

if (!(Test-Path -LiteralPath $destination -PathType Container)) {
    $temporary = Join-Path $cache ([guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $temporary -Force | Out-Null
    try {
        # Python zipfile also handles ZIP LZMA used by the asset catalogue.
        $extract = @'
import sys
from zipfile import ZipFile

with ZipFile(sys.argv[1]) as archive:
    for name in sys.argv[3:]:
        if archive.getinfo(name).file_size == 0:
            raise ValueError('Empty asset: ' + name)
        archive.extract(name, sys.argv[2])
'@
        & py -3 -c $extract $archive $temporary @files
        if ($LASTEXITCODE -ne 0) { throw 'Extraction du PATCH-013 impossible.' }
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
        throw "Cache PATCH-013 incomplet : $destination"
    }
}
if ($PrepareOnly) { Write-Host "[OASIS LAB] PATCH-013 pret dans $destination" }
[pscustomobject]@{
    Model = Join-Path $destination 'xl500r-1982.glb'
    Rig = Join-Path $destination 'xl500r-1982-rig.json'
}
