@echo off
setlocal
cd /d "%~dp0" || exit /b 1
where cmake.exe >nul 2>&1 && goto configure
set "vswhere=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%vswhere%" goto tools
for /f "usebackq delims=" %%i in (`"%vswhere%" -latest -products * -find Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe`) do set "PATH=%%~dpi;%PATH%"
where cmake.exe >nul 2>&1 || goto tools

:configure
echo [Vulkan] Compilation du banc stereo MG2 x64
cmake.exe -S . -B build\vk-launcher -A x64 -DTORQUE_VK_PROBE=ON -DOASIS_LAUNCHER=ON -DCMAKE_BUILD_TYPE=Release || exit /b 1
cmake.exe --build build\vk-launcher --config Release --target TorqueVkProbe --parallel || exit /b 1
if not exist "build\bin\Release\OASIS.exe" (
    echo [Vulkan] Sortie absente : build\bin\Release\OASIS.exe
    exit /b 1
)
exit /b 0

:tools
echo [Vulkan] Visual Studio C++ x64 et CMake 3.24 ou plus requis.
exit /b 1
