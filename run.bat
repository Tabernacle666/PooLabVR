@echo off
setlocal
cd /d "%~dp0build-vulkan\bin\Release" || exit /b 1
OASIS.exe
exit /b %errorlevel%
