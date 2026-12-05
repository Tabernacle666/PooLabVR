@echo off
setlocal
set "OASIS_SETTINGS_FILE=%~dp0vulkan.local.ini"
set "OASIS_LOG_DIR=%~dp0logs"
set "OASIS_SCREENSHOT_DIR=%~dp0screenshots"
cd /d "%~dp0build-vk-native\bin\Release" || exit /b 1
OASIS.exe %*
exit /b %errorlevel%
