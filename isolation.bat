@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\Isolation.ps1"
exit /b %errorlevel%
