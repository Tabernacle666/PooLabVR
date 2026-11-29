@echo off
setlocal
set "OASIS_EXPORT_ARCHITECTURE=%~dp0build\architectural_room"
call "%~dp0pull_compile_run.bat" cosmos
exit /b %errorlevel%
