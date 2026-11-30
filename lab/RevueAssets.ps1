$ErrorActionPreference = 'Stop'
$blender = $env:BLENDER_EXE
if (!$blender) {
    $version = '4.5.12'
    $package = "blender-$version-windows-x64"
    $zip = "$package.zip"
    $source = 'https://download.blender.org/release/Blender4.5'
    $cache = Join-Path (Split-Path -Parent $PSScriptRoot) 'build\asset-review\tools'
    $installed = Join-Path $cache $package
    $blender = Join-Path $installed 'blender.exe'

    if (!(Test-Path -LiteralPath $blender -PathType Leaf)) {
        [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
        $staging = Join-Path $cache ([guid]::NewGuid().ToString('N'))
        New-Item -ItemType Directory -Path $staging -Force | Out-Null
        try {
            $checksums = (Invoke-WebRequest -UseBasicParsing -Uri "$source/blender-$version.sha256").Content
            $pattern = '(?im)^([a-f0-9]{64})[ \t]+\*?' + [regex]::Escape($zip) + '[ \t]*\r?$'
            $checksum = [regex]::Match($checksums, $pattern)
            if (!$checksum.Success) { throw "SHA-256 introuvable pour $zip." }
            $archive = Join-Path $staging $zip
            Write-Host "Telechargement de Blender $version portable (environ 400 Mo)..."
            $ProgressPreference = 'SilentlyContinue'
            Invoke-WebRequest -UseBasicParsing -Uri "$source/$zip" -OutFile $archive
            if ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash -ine $checksum.Groups[1].Value) {
                throw "SHA-256 incorrect pour $zip."
            }
            Write-Host 'Extraction de Blender portable...'
            Add-Type -AssemblyName System.IO.Compression.FileSystem
            [System.IO.Compression.ZipFile]::ExtractToDirectory($archive, $staging)
            $extracted = Join-Path $staging $package
            if (!(Test-Path -LiteralPath (Join-Path $extracted 'blender.exe') -PathType Leaf)) {
                throw 'blender.exe absent du ZIP.'
            }
            try { [IO.Directory]::Move($extracted, $installed) }
            catch [IO.IOException] {
                if (!(Test-Path -LiteralPath $blender -PathType Leaf)) { throw }
            }
        } finally {
            Remove-Item -LiteralPath $staging -Recurse -Force -ErrorAction SilentlyContinue
        }
    }
}
& $blender --factory-startup --python-exit-code 1 --python (Join-Path $PSScriptRoot 'RevueAssets.py')
exit $LASTEXITCODE
