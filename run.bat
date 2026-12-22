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
set "OASIS_SWENI="
if "%~1"=="" goto savanna
if /i "%~1"=="sweni" (
    if not "%~2"=="" goto invalid
    goto savanna
)
if /i "%~1"=="faune" goto herd
if /i not "%~1"=="sable" goto launch
if not "%~3"=="" goto invalid
for /L %%N in (1,1,10) do if "%~2"=="%%N" (
    set "OASIS_SOIL_SLEEP_MM=%%N"
    set "OASIS_LAUNCH_FIRST="
    set "OASIS_LAUNCH_SECOND="
    goto launch
)
goto invalid
:savanna
set "OASIS_SWENI=1"
set "OASIS_LAUNCH_FIRST="
goto launch
:herd
if not "%~3"=="" goto invalid
set "OASIS_BISONS=218000"
if not "%~2"=="" set "OASIS_BISONS=%~2"
for /f "eol=0 delims=0123456789" %%N in ("%OASIS_BISONS%") do goto invalid
if "%OASIS_BISONS:~0,1%"=="0" goto invalid
if not "%OASIS_BISONS:~7%"=="" goto invalid
if %OASIS_BISONS% GTR 2000000 goto invalid
set "OASIS_LAUNCH_FIRST="
set "OASIS_LAUNCH_SECOND="
goto launch
:invalid
echo Usage: run.bat faune [1-2000000]
echo        run.bat sweni
echo Usage: run.bat sable [1-10]
exit /b 2
:launch
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\LaunchSession.ps1"
exit /b %errorlevel%
