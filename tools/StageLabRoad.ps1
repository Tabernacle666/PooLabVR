# Poly Haven CC0 real asphalt PBR scans. Download only missing verified files.
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$root = Join-Path $repo 'build\vehicle-lab\road-pbr-v1'
foreach ($asset in @('asphalt_01','worn_asphalt')) {
    $folder = Join-Path $root $asset
    New-Item -ItemType Directory -Path $folder -Force | Out-Null
    $maps = @('diff','nor_gl','arm')
    $missing = @($maps | Where-Object { !(Test-Path -LiteralPath (Join-Path $folder "$_.jpg") -PathType Leaf) })
    if ($missing.Count -eq 0) { continue }
    $headers = @{'User-Agent'='OASIS vehicle laboratory (Poly Haven CC0 material download)'}
    $files = Invoke-RestMethod -Uri "https://api.polyhaven.com/files/$asset" -Headers $headers
    foreach ($map in $missing) {
        $entry = $files.$map.'2k'.jpg
        if (!$entry.url -or !$entry.md5) { throw "Poly Haven missing $asset/$map/2k.jpg" }
        $target = Join-Path $folder "$map.jpg"
        $tmp = "$target.part"
        try {
            Write-Host "OASIS road: $asset / $map"
            Invoke-WebRequest -UseBasicParsing -Uri $entry.url -Headers $headers -OutFile $tmp
            if ((Get-FileHash -LiteralPath $tmp -Algorithm MD5).Hash -ine $entry.md5) { throw "Invalid road texture checksum: $asset/$map" }
            Move-Item -LiteralPath $tmp -Destination $target -Force
        } finally { Remove-Item -LiteralPath $tmp -ErrorAction SilentlyContinue }
    }
}
$root
