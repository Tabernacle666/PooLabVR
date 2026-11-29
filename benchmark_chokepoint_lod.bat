@echo off
setlocal
set "OASIS_ARCHITECTURAL_VARIANTS=1"
call "%~dp0benchmark_chokepoint.bat"
exit /b %errorlevel%
