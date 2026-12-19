@echo off
setlocal
cd /d "%~dp0"
set "OASIS_PY=py -3"
where py.exe >nul 2>&1
if errorlevel 1 set "OASIS_PY=python"
:launch
%OASIS_PY% launcher.py --batch
if "%errorlevel%"=="42" goto launch
if errorlevel 1 pause
