@echo off
setlocal
cd /d "%~dp0" || exit /b 1
if not "%~1"=="" goto reference
set "exe=build\bin\Release\OASIS.exe"
if exist "%exe%" goto measure
call build.bat || exit /b 1
:measure
if not exist "%exe%" exit /b 1
set "report=build\vulkan-mg2.txt"
> "%report%" echo OASIS Vulkan - MG2 stereo hors ecran - sans OpenXR
if errorlevel 1 exit /b 1
>> "%report%" echo Modes 0 strategie, 1 marche, 2 vol, 2 mine puits, 3 tactique
>> "%report%" echo La derniere serie est la bataille renforcee.
>> "%report%" echo Elapsed exclut MG2. CPU including MG2 inclut la selection a 1.1 px.
>> "%report%" echo GPU draw x2 mesure le dessin des deux yeux ensemble sur la pose finale.
>> "%report%" echo Les copies et le casque sont exclus. Ce temps ne mesure pas les FPS du jeu.
if exist "build\vulkan-stereo.bmp" del /q "build\vulkan-stereo.bmp"
"%exe%" >> "%report%" 2>&1
set "result=%errorlevel%"
type "%report%"
if not "%result%"=="0" exit /b %result%
start "" notepad.exe "%CD%\%report%"
exit /b 0

:reference
echo [DX12] Reference Windows
call run-dx12.bat %*
exit /b %errorlevel%
