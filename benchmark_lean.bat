@echo off
setlocal
set "OASIS_ARCHITECTURAL_BENCH="
set "OASIS_LEAN=1"
set "OASIS_LEAN_BLAST=1"
if /i "%~1"=="clean" set "OASIS_LEAN_BLAST="
if /i "%~1"=="baseline" (
  set "OASIS_LEAN="
  set "OASIS_LEAN_BLAST="
)
call "%~dp0pull_compile_run.bat" chokepoint
exit /b %errorlevel%
