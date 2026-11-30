@echo off
setlocal
set "OASIS_CHOKEPOINT_GPU_TIMING="
set "OASIS_ARCHITECTURAL_BENCH=1"
call "%~dp0pull_compile_run.bat" chokepoint
exit /b %errorlevel%
