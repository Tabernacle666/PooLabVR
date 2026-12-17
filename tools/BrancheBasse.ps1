$ErrorActionPreference='Stop'
$repo=Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $repo
if ((& git branch --show-current).Trim() -ne 'team/vegetation') {throw 'branchebasse.bat requires team/vegetation'}
$stamp=Get-Date -Format 'yyyyMMdd-HHmmss-fff'
$root=Join-Path $repo "diagnostics/branchebasse/$stamp-r10km"
$raw=Join-Path $root 'raw'
$report=Join-Path $root 'report'
New-Item -ItemType Directory -Force -Path $raw,$report | Out-Null
$env:OASIS_BRANCH_BENCH_ROOT=$raw
$env:OASIS_PLANET_SHORT='1'
Remove-Item Env:OASIS_ISOLATION_ROOT -ErrorAction SilentlyContinue
$results=@()
$failed=$false
try {
    foreach ($profile in @('100','clever')) {
        $env:OASIS_LOW_BRANCHES=$profile
        $launcher=if ($profile -eq '100') {'pull_compile_run.bat'} else {'run.bat'}
        Write-Host "MED / $profile"
        $code=1
        try {
            & (Join-Path $repo $launcher) benchmark radius 10 tree med
            $code=$LASTEXITCODE
        } catch {Write-Host $_.Exception.Message}
        $folder=Join-Path $raw $profile
        $log=Join-Path $folder 'OASIS.log'
        $meta=Join-Path $folder 'session.json'
        $complete=$false
        if (Test-Path -LiteralPath $meta) {Copy-Item -LiteralPath $meta -Destination (Join-Path $report "$profile-session.json")}
        if (Test-Path -LiteralPath $log) {
            $lines=@(Get-Content -LiteralPath $log | Where-Object {$_ -match '^(planet_(benchmark|composition|stage_begin|stage_end|warmup_begin)|mg2_a09_source |arb1_botanical |world_bake_(begin|complete|end)|erreur=)'})
            $complete=($code -eq 0 -and [bool]($lines -match '^planet_benchmark_end reason=complete') -and @($lines -match '^planet_stage_end ').Count -eq 2)
            # Keep one sample per second for GPU/CPU and VRAM trends, not per-frame traces.
            $progress=@(Get-Content -LiteralPath $log | Where-Object {$_ -match '^planet_progress stage=[12] '})
            $lines | Set-Content -LiteralPath (Join-Path $report "$profile-summary.log") -Encoding UTF8
            $progress | Set-Content -LiteralPath (Join-Path $report "$profile-progress.log") -Encoding UTF8
            if (!$complete) {Get-Content -LiteralPath $log -Tail 60 | Set-Content -LiteralPath (Join-Path $report "$profile-error-tail.log") -Encoding UTF8}
        }
        if (!$complete) {$failed=$true}
        $results+= [pscustomobject]@{profile=$profile;exit_code=$code;complete=$complete}
        ConvertTo-Json -InputObject @($results) -Depth 4 | Set-Content -LiteralPath (Join-Path $report 'results.json') -Encoding UTF8
        Write-Host "complete=$complete exit=$code"
    }
} finally {
    Remove-Item Env:OASIS_BRANCH_BENCH_ROOT,Env:OASIS_LOW_BRANCHES,Env:OASIS_PLANET_SHORT -ErrorAction SilentlyContinue
    $zip="$root.zip"
    Compress-Archive -Path (Join-Path $report '*') -DestinationPath $zip -Force
    Write-Host "ZIP : $zip"
}
if ($failed) {exit 1}
exit 0
