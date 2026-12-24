@echo off
setlocal
if not defined OASIS_LSS_VRAM_INDICES set "OASIS_LSS_VRAM_INDICES=1"
set "OASIS_LAUNCH_FIRST=%~1"
set "OASIS_LAUNCH_SECOND=%~2"
set "OASIS_LAUNCH_THIRD=%~3"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\LaunchSession.ps1"
exit /b %errorlevel%
