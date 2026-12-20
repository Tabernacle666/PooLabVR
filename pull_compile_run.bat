@echo off
setlocal
set "OASIS_LAUNCH_FIRST=%~1"
set "OASIS_LAUNCH_SECOND=%~2"
set "OASIS_LAUNCH_THIRD=%~3"
set "OASIS_LAUNCH_FOURTH=%~4"
set "OASIS_LAUNCH_FIFTH=%~5"
set "OASIS_LAUNCH_SIXTH=%~6"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\LaunchSession.ps1" -Build
exit /b %errorlevel%
