@echo off
setlocal
cd /d "%~dp0"
if not defined VULKAN_SDK (
  echo Vulkan SDK required: https://vulkan.lunarg.com/sdk/home
  exit /b 1
)
cmake -S . -B build-vk-native -G "Visual Studio 17 2022" -A x64 || exit /b 1
cmake --build build-vk-native --config Release --target OASISPackage --parallel 6
exit /b %errorlevel%
