@echo off
setlocal
cd /d "%~dp0"
cmake -S src/acuite -B build -G "Visual Studio 17 2022" -A x64
if errorlevel 1 exit /b 1
cmake --build build --config Release --target OASIS --parallel
exit /b %errorlevel%
