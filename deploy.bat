@echo off
setlocal
cd /d "%~dp0" || exit /b 1
call build.bat %* || goto failed
call run.bat || goto failed
pause
exit /b 0
:failed
echo Aucune desinstallation automatique. Journal dans %%LOCALAPPDATA%%\OASIS\Quest3S\quest3s.log
pause
exit /b 1
