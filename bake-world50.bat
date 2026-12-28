@echo off
rem The build owns provisioning, GPU validation, cancellation and staging.
call "%~dp0build.bat" %*
exit /b %errorlevel%
