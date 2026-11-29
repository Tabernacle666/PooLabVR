@echo off
setlocal
set "OASIS_ARCHITECTURAL_BENCH=1"
set "BENCH_MODE=coolprit"
if /i "%~1"=="terr" set "BENCH_MODE=terr"
call "%~dp0pull_compile_run.bat" %BENCH_MODE%
exit /b %errorlevel%
