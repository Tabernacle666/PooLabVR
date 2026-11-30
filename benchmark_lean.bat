@echo off
setlocal
set "OASIS_ARCHITECTURAL_BENCH="
set "OASIS_LEAN_NATIVE=1"
set "OASIS_LEAN_COMPARE=1"
if /i "%~1"=="baseline" set "OASIS_LEAN_NATIVE="
call "%~dp0pull_compile_run.bat" chokepoint
exit /b %errorlevel%
