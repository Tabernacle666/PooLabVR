@echo off
setlocal
set "OASIS_LAUNCH_FIRST=%~1"
set "OASIS_LAUNCH_SECOND=%~2"
set "OASIS_LAUNCH_THIRD=%~3"
set "OASIS_LAUNCH_FOURTH=%~4"
set "OASIS_LAUNCH_FIFTH=%~5"
set "OASIS_LAUNCH_SIXTH=%~6"
set "OASIS_SOIL_SLEEP_MM=10"
set "OASIS_BISONS="
if "%~1"=="" goto herd
if /i "%~1"=="faune" goto herd
if /i not "%~1"=="sable" goto launch
if not "%~3"=="" goto invalid
for /L %%N in (1,1,10) do if "%~2"=="%%N" (
    set "OASIS_SOIL_SLEEP_MM=%%N"
    set "OASIS_LAUNCH_FIRST="
    set "OASIS_LAUNCH_SECOND="
    goto launch
)
:herd
if not "%~3"=="" goto invalid
set "OASIS_BISONS=218000"
if not "%~2"=="" set "OASIS_BISONS=%~2"
set "OASIS_LAUNCH_FIRST="
set "OASIS_LAUNCH_SECOND="
goto launch
:invalid
echo Usage: run.bat faune [1-2000000]
echo Usage: run.bat sable [1-10]
exit /b 2
:launch
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\LaunchSession.ps1"
exit /b %errorlevel%
