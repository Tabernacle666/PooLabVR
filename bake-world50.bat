@echo off
setlocal
cd /d "%~dp0"
if not defined OASIS_WORLD50 set "OASIS_WORLD50=%LOCALAPPDATA%\OASIS\world50.bin"
set "VISIT_CACHE=%TEMP%\oasis-world50"
set "PY=%LOCALAPPDATA%\OASIS\world50-python\Scripts\python.exe"
if not exist "%PY%" (
    py -3 -m venv "%LOCALAPPDATA%\OASIS\world50-python" || goto error
)
"%PY%" -m pip install numpy scipy tifffile imagecodecs requests || goto error
"%PY%" tools\bake_world50.py || goto error
echo Atlas termine.
pause
exit /b 0
:error
echo Bake interrompu. Relancer pour reprendre.
pause
exit /b 1
