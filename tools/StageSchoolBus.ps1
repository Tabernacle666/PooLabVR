# Export the exact creator-approved local 013 Blender scene once.
$ErrorActionPreference='Stop'
$repo=Split-Path -Parent $PSScriptRoot
$atelier=Join-Path (Split-Path -Parent $repo) 'BlenderConnector'
$source=Join-Path $atelier 'outputs\atelier\013-f256-bus-continuity\013-f256-bus-continuity.blend'
if ($env:OASIS_BUS_BLEND) {$source=$env:OASIS_BUS_BLEND}
if (!(Test-Path -LiteralPath $source -PathType Leaf)) {throw "Modele 013 approuve introuvable : $source"}
$script=Join-Path $PSScriptRoot 'ExportSchoolBus.py'
$hash=(Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash
$version=(Get-FileHash -LiteralPath $script -Algorithm SHA256).Hash
$folder=Join-Path $repo "build\vehicle-lab\bus013-$hash-$version"
$glb=Join-Path $folder 'F256-bus.glb'
if (!(Test-Path -LiteralPath $glb -PathType Leaf)) {
    $blender=Join-Path $atelier 'vendor\blender\blender.exe'
    if (!(Test-Path -LiteralPath $blender -PathType Leaf)) {throw "Blender portable introuvable : $blender"}
    New-Item -ItemType Directory -Force -Path $folder | Out-Null
    $tmp=Join-Path $folder ([guid]::NewGuid().ToString('N')+'.glb')
    $args='--background --factory-startup --python-exit-code 1 --python "'+$script+'" -- "'+$source+'" "'+$tmp+'"'
    $proc=Start-Process -FilePath $blender -ArgumentList $args -Wait -PassThru -NoNewWindow -RedirectStandardOutput (Join-Path $folder 'export.log') -RedirectStandardError (Join-Path $folder 'export.stderr.log')
    if ($proc.ExitCode -ne 0 -or !(Test-Path -LiteralPath $tmp -PathType Leaf)) {throw "Export bus 013 echoue : $folder"}
    Move-Item -LiteralPath $tmp -Destination $glb -Force
}
Write-Host "[OASIS] Bus 013 : $glb"
$glb
