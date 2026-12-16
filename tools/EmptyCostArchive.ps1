param(
    [Parameter(Mandatory=$true)][string]$Root,
    [Parameter(Mandatory=$true)][int]$RunCode
)
$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path -LiteralPath $Root).Path
$trace = Join-Path $Root 'empty\rtx\timeline.log'
$log = Join-Path $Root 'empty\OASIS.log'
$checks = [ordered]@{
    gpu_samples = $false
    second_stage = $false
    trace_complete = $false
    trace_footer = $false
    engine_complete = $false
}
if (Test-Path -LiteralPath $trace -PathType Leaf) {
    $checks.gpu_samples = [bool](Select-String -LiteralPath $trace -SimpleMatch 'empty_cost_gpu ' -Quiet)
    $checks.second_stage = [bool](Select-String -LiteralPath $trace -SimpleMatch 'planet_stage_begin stage=2' -Quiet)
    $checks.trace_complete = [bool](Select-String -LiteralPath $trace -SimpleMatch 'planet_benchmark_end reason=complete' -Quiet)
    $checks.trace_footer = [bool](Select-String -LiteralPath $trace -Pattern '^rtx_timeline_lost=\d+$' -Quiet)
}
if (Test-Path -LiteralPath $log -PathType Leaf) {
    $checks.engine_complete = [bool](Select-String -LiteralPath $log -SimpleMatch 'planet_benchmark_end reason=complete' -Quiet)
}
$ok = ($RunCode -eq 0) -and ($checks.Values -notcontains $false)
[ordered]@{exit_code=$RunCode; complete=$ok; checks=$checks} |
    ConvertTo-Json -Depth 4 |
    Set-Content -LiteralPath (Join-Path $Root 'results.json') -Encoding UTF8
$zip = $Root + '.zip'
Compress-Archive -Path (Join-Path $Root '*') -DestinationPath $zip -Force
Write-Host "ZIP : $zip"
if (!$ok) {
    Write-Warning 'Benchmark incomplete; archive preserved for diagnosis.'
    exit 1
}
exit 0
