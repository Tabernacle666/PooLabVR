@echo off
setlocal
set "OASIS_MODE=%~1"
if not defined OASIS_MODE set "OASIS_MODE=lod"
if /i "%~2"=="nobuild" (
    powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\NsightOneClick.ps1" -Mode "%OASIS_MODE%" -NoBuild
) else (
    powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\NsightOneClick.ps1" -Mode "%OASIS_MODE%"
)
set "OASIS_RESULT=%errorlevel%"
if not "%OASIS_RESULT%"=="0" (
    echo Nsight a signale une erreur. Voir les journaux affiches.
    pause
)
exit /b %OASIS_RESULT%
