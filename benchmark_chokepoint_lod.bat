@echo off
setlocal
set "OASIS_ARCHITECTURAL_VARIANTS="
call "%~dp0benchmark_chokepoint.bat"
exit /b %errorlevel%
