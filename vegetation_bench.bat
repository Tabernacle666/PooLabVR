@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\VegetationBench.ps1"
exit /b %errorlevel%
