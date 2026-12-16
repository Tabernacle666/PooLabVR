$ErrorActionPreference='Stop'
$repo=Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $repo
if ((& git branch --show-current).Trim() -ne 'team/vegetation') {throw 'Requires team/vegetation'}
$stamp=Get-Date -Format 'yyyyMMdd-HHmmss-fff'
$root=Join-Path $repo "diagnostics/vegetation/$stamp-r10km"
New-Item -ItemType Directory -Force -Path $root | Out-Null
$env:OASIS_VEGETATION_CAMPAIGN='1'
$env:OASIS_PLANET_SHORT='0'
$results=@()
$failed=$false
try {
    $cases=@(
        @{pct=100;mode='baseline'},
        @{pct=130;mode='baseline'},
        @{pct=130;mode='intelligent'},
        @{pct=150;mode='intelligent'},
        @{pct=200;mode='intelligent'}
    )
    if ($env:OASIS_VEGETATION_500 -eq '1') {$cases+=@{pct=500;mode='intelligent'}}
    foreach ($case in $cases) {
        $pct=$case.pct
        $mode=$case.mode
        $env:OASIS_BENCH_LEAF_PERCENT=[string]$pct
        $env:OASIS_BENCH_LEAF_MODE=$mode
        $folder=Join-Path $root "leaves-$pct-$mode"
        New-Item -ItemType Directory -Force -Path $folder | Out-Null
        $env:OASIS_ISOLATION_ROOT=$folder
        $launcher=if ($pct -eq 100) {'pull_compile_run.bat'} else {'run.bat'}
        Write-Host "Leaf $pct% $mode : radius 10 km; speeds 50/200/800"
        $code=1
        try {
            & (Join-Path $repo $launcher) benchmark radius 10 tree med *> (Join-Path $folder 'launcher.log')
            $code=$LASTEXITCODE
        } catch { $_ | Out-String | Add-Content -LiteralPath (Join-Path $folder 'launcher.log') }
        $log=Join-Path $folder 'med/OASIS.log'
        $complete=($code -eq 0 -and (Test-Path -LiteralPath $log) -and [bool](Select-String -LiteralPath $log -SimpleMatch 'planet_benchmark_end reason=complete' -Quiet))
        $results += [pscustomobject]@{leaf_percent=$pct;leaf_mode=$mode;radius_km=10;tree='med';exit_code=$code;complete=$complete}
        if (!$complete) {$failed=$true}
        $results | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $root 'results.json') -Encoding UTF8
        Write-Host "  complete=$complete exit=$code"
    }
} finally {
    $zip="$root.zip"
    Compress-Archive -Path (Join-Path $root '*') -DestinationPath $zip -Force
    Write-Host "ZIP : $zip"
}
if ($failed) {exit 1}
exit 0
