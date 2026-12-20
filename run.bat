@echo off
setlocal
cd /d "%~dp0" || exit /b 1
set "release=build\bin\Release"
if not "%~1"=="" goto compile
if not exist "%release%\OASIS.exe" goto compile
if not exist "%release%\OASIS.session-revision.json" goto compile
for /f %%i in ('git rev-parse --verify HEAD 2^>nul') do (
    findstr /l /c:"%%i" "%release%\OASIS.session-revision.json" >nul
    if not errorlevel 1 goto launcher
)
:compile
call build.bat
if errorlevel 1 exit /b 1
cd /d build\bin || exit /b 1
Release\OASIS.exe %*
exit /b %errorlevel%
:launcher
cd /d build\bin || exit /b 1
Release\OASIS.exe strategie
exit /b %errorlevel%
