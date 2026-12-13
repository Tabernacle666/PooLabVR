@echo off
setlocal
set "OASIS_FSERIES=F190"
set "LIGHT=sun"
if /i "%~1"=="F190" goto time
if /i "%~1"=="F256" (set "OASIS_FSERIES=F256"& goto time)
if /i "%~1"=="FT154" (set "OASIS_FSERIES=FT154"& goto time)
if not "%~1"=="" goto usage
:time
if /i "%~2"=="night" (set "LIGHT=night"& goto launch)
if /i "%~2"=="sun" goto launch
if not "%~2"=="" goto usage
:launch
if not "%~3"=="" goto usage
call "%~dp0pull_compile_run.bat" beta %LIGHT%
exit /b %errorlevel%
:usage
echo beta_camion.bat [F190^|F256^|FT154] [sun^|night]
exit /b 2
