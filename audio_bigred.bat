@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\radio\BigRed.ps1"
exit /b %errorlevel%
