@echo off
setlocal
set "OASIS_MUNICIPAL_FLAT=1"
if /i "%~1"=="build" (
    call "%~dp0pull_compile_run.bat"
) else (
    call "%~dp0run.bat"
)
exit /b %errorlevel%
