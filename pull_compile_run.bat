@echo off
setlocal
cd /d "%~dp0"
for /f %%b in ('git branch --show-current') do set "BRANCH=%%b"
if not "%BRANCH%"=="vulkan" (echo Checkout vulkan first. & exit /b 1)
git pull --ff-only origin vulkan || exit /b 1
call build.bat || exit /b 1
call run.bat %*
exit /b %errorlevel%
