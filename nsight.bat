@echo off
setlocal
set "OASIS_MODE=%~1"
if not defined OASIS_MODE set "OASIS_MODE=lod"
if /i "%~2"=="build" (
    powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\RunSession.ps1" -Mode "%OASIS_MODE%" -Nsight -Build
) else (
    powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\RunSession.ps1" -Mode "%OASIS_MODE%" -Nsight
)
exit /b %errorlevel%
