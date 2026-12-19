@echo off
setlocal
cd /d "%~dp0"
where py.exe >nul 2>&1
if errorlevel 1 goto python
py -3 launcher.py
goto done
:python
python launcher.py
:done
if errorlevel 1 pause
