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
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $temporary = Join-Path $cache ([guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $temporary -Force | Out-Null
    try {
        $zip = [IO.Compression.ZipFile]::OpenRead($archive)
        try {
            foreach ($file in $files) {
                $entry = $zip.GetEntry($file)
                if ($null -eq $entry -or $entry.Length -eq 0) {
                    throw "Fichier absent ou vide dans PATCH-013 : $file"
                }
                $outputPath = Join-Path $temporary $file
                [IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $outputPath)
                if ((Get-Item -LiteralPath $outputPath).Length -ne $entry.Length) {
                    throw "Extraction incomplete : $file"
                }
            }
        } finally {
            $zip.Dispose()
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
        throw "Cache PATCH-013 incomplet : $destination"
    }
}
if ($PrepareOnly) { Write-Host "[OASIS LAB] PATCH-013 pret dans $destination" }
[pscustomobject]@{
    Model = Join-Path $destination 'xl500r-1982.glb'
    Rig = Join-Path $destination 'xl500r-1982-rig.json'
}
