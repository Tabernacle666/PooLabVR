$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$bin=Join-Path $root 'build\bin\Release'
$exe=Join-Path $bin 'OASIS.exe'
$managedCache=$false
$env:OASIS_SESSION_MODE='acuite'
$game=Start-Process -FilePath $exe -WorkingDirectory $bin -ArgumentList @('acuite') -Wait -PassThru
exit $game.ExitCode
