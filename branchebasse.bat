@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\BrancheBasse.ps1"
exit /b %errorlevel%
