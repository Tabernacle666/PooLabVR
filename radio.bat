@echo off
setlocal
cd /d "%~dp0"
where py >nul 2>&1
if errorlevel 1 (
    python -B tools\radio\radio.py
) else (
    py -3 -B tools\radio\radio.py
)
if errorlevel 1 pause
