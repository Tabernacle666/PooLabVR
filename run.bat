@echo off
setlocal
cd /d "%~dp0build-vk-native\bin\Release" || exit /b 1
OASIS.exe
exit /b %errorlevel%
