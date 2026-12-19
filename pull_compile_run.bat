@echo off
setlocal
cd /d "%~dp0"
git pull --ff-only origin integration || (pause & exit /b 1)
call run.bat
