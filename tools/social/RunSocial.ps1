param([string]$Exe,[string]$Repo,[string]$Bin)
$ErrorActionPreference='Stop'
if ($env:OASIS_SOCIAL_AGENT -ne '1') {
    $env:OASIS_LARA_BIN=Join-Path $Repo 'art/social/Lara20.bin'
    $env:OASIS_SOCIAL_ASSETS=Join-Path $Repo 'assets/packs/oasis_mg2_v1/geometry'
    $localDir=Join-Path $Repo '.oasis-local'
    New-Item -ItemType Directory -Force -Path $localDir | Out-Null
    $env:OASIS_SOCIAL_GPU_LOG=Join-Path $localDir ("social-gpu-{0}.log" -f $PID)
    Set-Content -LiteralPath $env:OASIS_SOCIAL_GPU_LOG -Encoding ASCII -Value "social_gpu_session=$(Get-Date -Format o)"
    try {
        if (!(Test-Path -LiteralPath $env:OASIS_LARA_BIN)) { throw 'Missing art/social/Lara20.bin' }
        if (!(Test-Path -LiteralPath (Join-Path $Repo 'art/social/Lara20.rig'))) { throw 'Missing art/social/Lara20.rig' }
        if (!(Test-Path -LiteralPath (Join-Path $Repo 'art/social/Lara20.face'))) { throw 'Missing art/social/Lara20.face' }
        Write-Host 'Lara 20 | Xbox RT talk, hold right stick vertically to change stance | LB/RB mode: ragdoll, freeze, walk. Left stick move, right stick look/hold to steer | VR trigger pinch, grip hold | A outfit, B breath 1-10/off, RB+Back limits, D-pad brows/visemes, RB+D-pad poses | X crouch, Y capture, R3 fly, L3 drop, RB+L3 freeze, Back reset'
        $game=Start-Process -FilePath $Exe -WorkingDirectory $Bin -ArgumentList @('--interactive') -Wait -PassThru
        $code=$game.ExitCode
        Get-Content -LiteralPath $env:OASIS_SOCIAL_GPU_LOG | ForEach-Object { Write-Host $_ }
        Write-Host "SOCIAL GPU exit=$code log=$env:OASIS_SOCIAL_GPU_LOG"
        exit $code
    } finally {
        Remove-Item Env:OASIS_LARA_BIN,Env:OASIS_SOCIAL_ASSETS,Env:OASIS_SOCIAL_GPU_LOG -ErrorAction SilentlyContinue
    }
}
$root=if($env:OASIS_SOCIAL_RUNTIME){$env:OASIS_SOCIAL_RUNTIME}else{Join-Path $env:LOCALAPPDATA 'OASIS\social-runtime'}
$env:OASIS_SOCIAL_RUNTIME=$root
& (Join-Path $PSScriptRoot 'SetupSocial.ps1') -Root $root
$python=Join-Path $root 'venv\Scripts\python.exe'
$ipc=Join-Path ([IO.Path]::GetTempPath()) ('oasis-social-'+[Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $ipc | Out-Null
$env:OASIS_SOCIAL_IPC=$ipc
$env:PYTHONUTF8='1'
$env:PYTHONIOENCODING='utf-8'
$env:OASIS_SOCIAL_ASSETS=Join-Path $Repo 'assets\packs\oasis_mg2_v1\geometry'
$logs=Join-Path $Repo ('diagnostics\social\'+(Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
New-Item -ItemType Directory -Force -Path $logs | Out-Null
Write-Host "SOCIAL : journal $logs\social.log"
$agent=$null;$game=$null;$code=1
try {
    $script=Join-Path $PSScriptRoot 'social_agent.py'
    $agent=Start-Process -FilePath $python -ArgumentList @('-u',('"' + $script + '"')) -WindowStyle Hidden -RedirectStandardOutput (Join-Path $logs 'social.log') -RedirectStandardError (Join-Path $logs 'social-error.log') -PassThru
    $game=Start-Process -FilePath $Exe -WorkingDirectory $Bin -ArgumentList @('--interactive','--diagnostic',('"' + $logs + '"')) -PassThru
    while (!$game.HasExited) {
        if ($agent.HasExited) {
            Write-Host "SOCIAL : service arrêté (voir $logs\social.log)."
            break
        }
        Start-Sleep -Milliseconds 500
    }
    if (!$game.HasExited) {$game.WaitForExit()}
    $code=$game.ExitCode
} finally {
    New-Item -ItemType File -Force -Path (Join-Path $ipc 'stop') | Out-Null
    if ($agent -and !$agent.HasExited -and !$agent.WaitForExit(5000)) {
        & taskkill.exe /PID $agent.Id /T /F | Out-Null
    }
    Remove-Item -LiteralPath $ipc -Recurse -Force -ErrorAction SilentlyContinue
    Remove-Item Env:OASIS_SOCIAL_IPC -ErrorAction SilentlyContinue
    Remove-Item Env:OASIS_SOCIAL_ASSETS -ErrorAction SilentlyContinue
}
exit $code
