# Stage the selected GLB and rig metadata for the vehicle session.
param([Parameter(Mandatory=$true)][ValidateSet('bike','bigred')][string]$Vehicle)
$ErrorActionPreference = 'Stop'

$repo = Split-Path -Parent $PSScriptRoot
$package = switch ($Vehicle) {
    'bike' { @{Archive='PATCH-013-xl500r-1982.zip';Model='xl500r-1982'} }
    'bigred' { @{Archive='PATCH-014-atc250es-1985.zip';Model='atc250es-1985'} }
}
$archive = Join-Path (Join-Path $repo 'patches') $package.Archive
$cache = Join-Path $repo 'build\vehicle-lab'
$hash = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant()
$destination = Join-Path $cache ("$Vehicle-" + $hash)
$files = @("$($package.Model).glb", "$($package.Model)-rig.json")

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
        if ($LASTEXITCODE -ne 0) { throw "Extraction impossible : $archive" }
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
[pscustomobject]@{
    Model = Join-Path $destination $files[0]
    Rig = Join-Path $destination $files[1]
}
