$ErrorActionPreference='Stop'
$repo=Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $repo
$branch=(& git branch --show-current).Trim()
if ($branch -ne 'team/moteur') {throw 'isolation.bat requires team/moteur'}
$stamp=Get-Date -Format 'yyyyMMdd-HHmmss-fff'
$root=Join-Path $repo "diagnostics/isolation/$stamp-r10km"
New-Item -ItemType Directory -Force -Path $root | Out-Null
$env:OASIS_ISOLATION_ROOT=$root
$env:OASIS_PLANET_SHORT='1'
$profiles=@('empty','ground','grass','trees','lightpole','offices')
$results=@()
$failed=$false
try {
    for ($i=0;$i -lt $profiles.Count;$i++) {
        $profile=$profiles[$i]
        $folder=Join-Path $root $profile
        New-Item -ItemType Directory -Force -Path $folder | Out-Null
        $launcher=if ($i -eq 0) {'pull_compile_run.bat'} else {'run.bat'}
        Write-Host "[$($i+1)/$($profiles.Count)] $profile"
        $code=1
        try {
            & (Join-Path $repo $launcher) benchmark radius 10 $profile *> (Join-Path $folder 'launcher.log')
            $code=$LASTEXITCODE
        } catch {
            $_ | Out-String | Add-Content -LiteralPath (Join-Path $folder 'launcher.log')
        }
        $log=Join-Path $folder 'OASIS.log'
        $complete=($code -eq 0 -and (Test-Path -LiteralPath $log) -and
            [bool](Select-String -LiteralPath $log -SimpleMatch 'planet_benchmark_end reason=complete' -Quiet))
        if (!$complete) {$failed=$true}
        $results+= [pscustomobject]@{profile=$profile;exit_code=$code;complete=$complete}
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
