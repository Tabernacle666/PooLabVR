@echo off
setlocal
cd /d "%~dp0" || exit /b 1
set "apk=android\test\OASIS-Quest3S.apk"
if /i "%~1"=="source" (
    python android\package.py || exit /b 1
    set "apk=build\OASIS-Quest3S.apk"
)
if not exist "%apk%" (
    echo APK absent. Extrais tout le ZIP.
    exit /b 1
)
if not exist build\bin\Release mkdir build\bin\Release
set "csc=%SystemRoot%\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
if not exist "%csc%" set "csc=%SystemRoot%\Microsoft.NET\Framework\v4.0.30319\csc.exe"
"%csc%" /nologo /target:exe /optimize+ /reference:System.IO.Compression.dll /reference:System.IO.Compression.FileSystem.dll /resource:"%apk%",OASIS.apk /out:"build\bin\Release\OASIS.exe" android\Deploy.cs
exit /b %errorlevel%
