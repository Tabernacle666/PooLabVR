param([string]$Exe,[string]$Repo,[string]$Bin)
$ErrorActionPreference='Stop'
if ($env:OASIS_SOCIAL_AGENT -ne '1') {
    $env:OASIS_LARA_BIN=Join-Path $Repo 'art/social/Lara17.bin'
    $env:OASIS_SOCIAL_ASSETS=Join-Path $Repo 'assets/packs/oasis_mg2_v1/geometry'
    $localDir=Join-Path $Repo '.oasis-local'
    New-Item -ItemType Directory -Force -Path $localDir | Out-Null
    $env:OASIS_SOCIAL_GPU_LOG=Join-Path $localDir ("social-gpu-{0}.log" -f $PID)
    Set-Content -LiteralPath $env:OASIS_SOCIAL_GPU_LOG -Encoding ASCII -Value "social_gpu_session=$(Get-Date -Format o)"
    try {
        if (!(Test-Path -LiteralPath $env:OASIS_LARA_BIN)) { throw 'Missing art/social/Lara17.bin' }
        if (!(Test-Path -LiteralPath (Join-Path $Repo 'art/social/Lara17.rig'))) { throw 'Missing art/social/Lara17.rig' }
        if (!(Test-Path -LiteralPath (Join-Path $Repo 'art/social/Lara17.face'))) { throw 'Missing art/social/Lara17.face' }
        if (!(Test-Path -LiteralPath (Join-Path $Repo 'art/social/Lara17.xpbd'))) { throw 'Missing art/social/Lara17.xpbd' }
        Write-Host 'Lara 17 | A saute, Start cycle pause / marche / ragdoll. L3 relache, R3 vol. X et Y sur Quest uniquement.'
        Write-Host 'Marche | Stick gauche pour avancer. Stick droit pour regarder, maintenir en butee pour tourner.'
        Write-Host 'Stick droit | Haut pour les pointes, diagonale haute pour pivoter. Bas pour accroupie / quatre pattes / ramper. Haut pour remonter.'
        Write-Host 'Back change de page | Croix G-D / B-H | densite / longueur, tenue / souffle (2), bouche / sourcils, vent / pluie, pose / limites.'
        Write-Host 'Tenue | Cotton Legacy / Contour XPBD / Bandeau XPBD / Camisole XPBD. Croix gauche-droite pour comparer.'
        Write-Host 'Back + gauche / droite / bas | Vent / pluie / retour initial. Quest X posture, Y capture, gachette pince, poignee tient.'
        $game=Start-Process -FilePath $Exe -WorkingDirectory $Bin -ArgumentList @('--interactive') -Wait -PassThru
        $code=$game.ExitCode
        Get-Content -LiteralPath $env:OASIS_SOCIAL_GPU_LOG | Where-Object { $_ -notlike 'xpbd *' } | ForEach-Object { Write-Host $_ }
        $samples = @{}
        $clothTimes = @{}
        $peakBefore = @{}
        $peakAfter = @{}
        $culture = [Globalization.CultureInfo]::InvariantCulture
        foreach ($line in [System.IO.File]::ReadLines($env:OASIS_SOCIAL_GPU_LOG)) {
            if ($line -match '^xpbd .*roots=(\d+) .*style=(\d+) weather=(\d+) cotton=(\d+) .*cloth_gpu_ms=([0-9.]+) .*total_ms=([0-9.]+)') {
                $key = "roots=$($Matches[1]) style=$($Matches[2]) weather=$($Matches[3]) cotton=$($Matches[4])"
                if (!$samples.ContainsKey($key)) { $samples[$key]=[System.Collections.Generic.List[double]]::new() }
                if (!$clothTimes.ContainsKey($key)) { $clothTimes[$key]=[System.Collections.Generic.List[double]]::new() }
                $clothTimes[$key].Add([double]::Parse($Matches[5],$culture))
                $samples[$key].Add([double]::Parse($Matches[6],$culture))
                if ($line -match 'max_err_before_mm=([0-9.]+) max_err_after_mm=([0-9.]+)') {
                    $peakBefore[$key]=[Math]::Max([double]$peakBefore[$key],[double]::Parse($Matches[1],$culture))
                    $peakAfter[$key]=[Math]::Max([double]$peakAfter[$key],[double]::Parse($Matches[2],$culture))
                }
            }
        }
        foreach ($name in $samples.Keys) {
            $a=$samples[$name]
            $a.Sort()
            $gpuCloth=$clothTimes[$name]
            $gpuCloth.Sort()
            Write-Host ("Hair02 {0} Textile GPU ms median={1:F3} p95={2:F3}" -f $name,$gpuCloth[[math]::Ceiling($gpuCloth.Count/2)-1],$gpuCloth[[math]::Ceiling($gpuCloth.Count*0.95)-1])
            Write-Host ("Hair02 {0} n={1} GPU ms median={2:F3} p95={3:F3} max={4:F3}" -f $name,$a.Count,$a[[math]::Ceiling($a.Count/2)-1],$a[[math]::Ceiling($a.Count*0.95)-1],$a[$a.Count-1])
            if ($peakAfter.ContainsKey($name)) {
                Write-Host ("Hair02 {0} max segment error mm before={1:F6} after={2:F6}" -f $name,$peakBefore[$name],$peakAfter[$name])
            }
        }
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
