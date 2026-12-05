@echo off
setlocal
cd /d "%~dp0"
if not exist build-vulkan\CMakeCache.txt (
  cmake -S . -B build-vulkan -G "Visual Studio 17 2022" -A x64 || exit /b 1
)
cmake --build build-vulkan --config Release --target OASISPackage --parallel 6
exit /b %errorlevel%
