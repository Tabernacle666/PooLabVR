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
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\EmptyCostArchive.ps1" -Root "%OASIS_ISOLATION_ROOT%" -RunCode %RUN_CODE%
exit /b %errorlevel%
