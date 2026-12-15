@echo off
setlocal
cd /d "%~dp0"
for /f "delims=" %%B in ('git branch --show-current') do set "BRANCH=%%B"
if not "%BRANCH%"=="team/moteur" (echo empty_cost.bat requires team/moteur & exit /b 2)
for /f "delims=" %%T in ('powershell.exe -NoProfile -Command "Get-Date -Format yyyyMMdd-HHmmss-fff"') do set "STAMP=%%T"
if not defined STAMP exit /b 2
set "OASIS_EMPTY_COST=1"
set "OASIS_PLANET_SHORT=1"
set "OASIS_ISOLATION_ROOT=%CD%\diagnostics\empty-cost\%STAMP%-r10km"
mkdir "%OASIS_ISOLATION_ROOT%" || exit /b 2
call pull_compile_run.bat benchmark radius 10 empty > "%OASIS_ISOLATION_ROOT%\launcher.log" 2>&1
set "RUN_CODE=%errorlevel%"
type "%OASIS_ISOLATION_ROOT%\launcher.log"
powershell.exe -NoProfile -Command "$ErrorActionPreference='Stop'; $r=$env:OASIS_ISOLATION_ROOT; $trace=Join-Path $r 'empty\rtx\timeline.log'; $log=Join-Path $r 'empty\OASIS.log'; $ok=(Test-Path -LiteralPath $trace) -and (Test-Path -LiteralPath $log) -and [bool](Select-String -LiteralPath $trace -SimpleMatch 'empty_cost_gpu ' -Quiet) -and [bool](Select-String -LiteralPath $trace -SimpleMatch 'planet_stage_begin stage=2' -Quiet) -and [bool](Select-String -LiteralPath $trace -SimpleMatch 'planet_benchmark_end reason=complete' -Quiet) -and [bool](Select-String -LiteralPath $trace -Pattern '^rtx_timeline_lost=\d+ @{exit_code=[int]$env:RUN_CODE;complete=($ok -and $env:RUN_CODE -eq '0')} | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $r 'results.json'); Compress-Archive -Path (Join-Path $r '*') -DestinationPath ($r+'.zip') -Force; Write-Host ('ZIP : '+$r+'.zip'); if (!$ok) {exit 1}"
if errorlevel 1 exit /b 1
exit /b %RUN_CODE%
 -Quiet) -and [bool](Select-String -LiteralPath $log -SimpleMatch 'planet_benchmark_end reason=complete' -Quiet); @{exit_code=[int]$env:RUN_CODE;complete=($ok -and $env:RUN_CODE -eq '0')} | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $r 'results.json'); Compress-Archive -Path (Join-Path $r '*') -DestinationPath ($r+'.zip') -Force; Write-Host ('ZIP : '+$r+'.zip'); if (!$ok) {exit 1}"
if errorlevel 1 exit /b 1
exit /b %RUN_CODE%
