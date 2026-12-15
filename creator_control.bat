@echo off
setlocal
set "PROJECT=%~dp0tools\CreatorControlCenter\CreatorControlCenter.csproj"
set "OUT=%LOCALAPPDATA%\OASIS\CreatorControlCenter\app"
if not exist "%OUT%\CreatorControlCenter.exe" (
  where dotnet >nul 2>&1 || (echo .NET 10 SDK x64 requis pour la premiere compilation.& pause & exit /b 1)
  dotnet publish "%PROJECT%" -c Release -r win-x64 --self-contained true -o "%OUT%" || (pause & exit /b 1)
)
if /i "%~1"=="build" (
  dotnet publish "%PROJECT%" -c Release -r win-x64 --self-contained true -o "%OUT%" || (pause & exit /b 1)
)
start "" "%OUT%\CreatorControlCenter.exe"
