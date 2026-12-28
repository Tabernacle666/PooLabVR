# Build-only adapter. Run the team's normal asset staging in this process.
# At the interactive launch boundary record the model paths instead of opening VR.
param([Parameter(Mandatory=$true)][string]$OutputFile)
$ErrorActionPreference = 'Stop'
$env:OASIS_STAGE_OUTPUT = $OutputFile
$env:OASIS_STAGE_BINARY = (Resolve-Path -LiteralPath 'build\bin\Release\OASIS.exe').Path

function Start-Process {
    param([string]$FilePath, [string]$WorkingDirectory, [string[]]$ArgumentList,
          [switch]$Wait, [switch]$PassThru, [string]$WindowStyle)
    if ($FilePath -ne $env:OASIS_STAGE_BINARY -or $ArgumentList.Count -ne 1 -or $ArgumentList[0] -ne '--interactive') {
        throw "Unexpected launch during resource staging: $FilePath"
    }
    $runtime = @{}
    foreach ($item in Get-ChildItem Env:OASIS_*) {
        if ($item.Name -match '^OASIS_(\w+_(GLB|MODEL)|COOP_\w+|REGARD_FRAME|FABLES_ASSET|FABLES_PRINT|LIBRARY_PRINT|CULTURE_BOOKCASE|CULTURE_SOFA|ATELIER|KENO|BAKE_CACHE|WORLD_BAKE|VEGETATION_PARK|CULTURE_LAB|LSS_VRAM_INDICES|SOIL_SLEEP_MM)$') {
            $runtime[$item.Name] = $item.Value
        }
    }
    $runtime | ConvertTo-Json | Set-Content -LiteralPath $env:OASIS_STAGE_OUTPUT -Encoding UTF8
    [pscustomobject]@{ ExitCode=0; Id=$PID }
}

& '.\tools\LaunchSession.ps1'
exit $LASTEXITCODE
