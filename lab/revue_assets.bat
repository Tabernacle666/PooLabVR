@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0RevueAssets.ps1"
exit /b %errorlevel%
