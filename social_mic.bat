@echo off
setlocal
if not defined OASIS_SOCIAL_RUNTIME set "OASIS_SOCIAL_RUNTIME=%LOCALAPPDATA%\OASIS\social-runtime"
set "PY=%OASIS_SOCIAL_RUNTIME%\venv\Scripts\python.exe"
if not exist "%PY%" (
  echo Environnement SOCIAL absent. Lancer run.bat social une fois.
  exit /b 1
)
"%PY%" -u "%~dp0tools\social\mic_probe.py"
exit /b %errorlevel%
