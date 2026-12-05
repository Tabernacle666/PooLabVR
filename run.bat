@echo off
setlocal
set "OASIS_LOG_DIR=%~dp0logs"
cd /d "%~dp0build-vk-native\bin\Release" || exit /b 1
OASIS.exe
exit /b %errorlevel%
