@echo off
setlocal
cd /d "%~dp0" || exit /b 1
where cmake.exe >nul 2>&1
if errorlevel 1 (
    for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -find Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe`) do set "PATH=%%~dpi;%PATH%"
)
where cmake.exe >nul 2>&1 || goto tools
cmake -S . -B build -A x64 || exit /b 1
cmake --build build --config Release --target Coeur --parallel || exit /b 1
if not exist "build\bin\Release\OASIS.exe" exit /b 1
exit /b 0
:tools
echo Visual Studio C++ x64 et CMake 3.24 ou plus requis.
exit /b 1
