@echo off
setlocal
if not defined BLENDER_EXE set "BLENDER_EXE=blender"
"%BLENDER_EXE%" --factory-startup --python-exit-code 1 --python "%~dp0RevueAssets.py"
exit /b %errorlevel%
