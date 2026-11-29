@echo off
setlocal
if not defined OASIS_AFTERMATH_DIR set "OASIS_AFTERMATH_DIR=%~dp0.oasis-local\aftermath\crashes"
if not defined OASIS_AFTERMATH_DEBUG_DIR set "OASIS_AFTERMATH_DEBUG_DIR=%~dp0.oasis-local\aftermath\debug"
if /i "%~1"=="setup" (
  powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\AftermathSetup.ps1" -Action Setup
  exit /b
)
if not "%~1"=="" (
  echo Usage: aftermath.bat [setup]
  exit /b 2
)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\AftermathSetup.ps1" -Action Check
if errorlevel 1 exit /b 2
set "OASIS_RTX_PROFILE=aftermath"
call "%~dp0run.bat" lod verbose
exit /b %errorlevel%
