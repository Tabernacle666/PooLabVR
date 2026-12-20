@echo off
setlocal
cd /d "%~dp0" || exit /b 1
if exist "build\bin\Release\OASIS.exe" goto play
call build.bat || exit /b 1
:play
"build\bin\Release\OASIS.exe"
exit /b %errorlevel%
