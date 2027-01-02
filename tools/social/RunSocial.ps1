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
        # Integration packages the literal asset paths in this script.
        if (!(Test-Path -LiteralPath (Join-Path $Repo 'art/social/Lara17.brume.xpbd') -PathType Leaf)) { throw 'Missing art/social/Lara17.brume.xpbd' }
        if (!(Test-Path -LiteralPath (Join-Path $Repo 'art/social/Lara17.brume.drape') -PathType Leaf)) { throw 'Missing art/social/Lara17.brume.drape' }
        if (!(Test-Path -LiteralPath (Join-Path $Repo 'art/social/Lara17.elan.xpbd') -PathType Leaf)) { throw 'Missing art/social/Lara17.elan.xpbd' }
        if (!(Test-Path -LiteralPath (Join-Path $Repo 'art/social/Lara17.elan.drape') -PathType Leaf)) { throw 'Missing art/social/Lara17.elan.drape' }
        if (!(Test-Path -LiteralPath (Join-Path $Repo 'art/social/Lara17.aube.xpbd') -PathType Leaf)) { throw 'Missing art/social/Lara17.aube.xpbd' }
        if (!(Test-Path -LiteralPath (Join-Path $Repo 'art/social/Lara17.aube.drape') -PathType Leaf)) { throw 'Missing art/social/Lara17.aube.drape' }
        if (!(Test-Path -LiteralPath (Join-Path $Repo 'art/social/Lara17.sillage.xpbd') -PathType Leaf)) { throw 'Missing art/social/Lara17.sillage.xpbd' }
        if (!(Test-Path -LiteralPath (Join-Path $Repo 'art/social/Lara17.sillage.drape') -PathType Leaf)) { throw 'Missing art/social/Lara17.sillage.drape' }
        if (!(Test-Path -LiteralPath (Join-Path $Repo 'art/social/Lara17.rivage.xpbd') -PathType Leaf)) { throw 'Missing art/social/Lara17.rivage.xpbd' }
        if (!(Test-Path -LiteralPath (Join-Path $Repo 'art/social/Lara17.rivage.drape') -PathType Leaf)) { throw 'Missing art/social/Lara17.rivage.drape' }
        if (!(Test-Path -LiteralPath (Join-Path $Repo 'art/social/Lara17.iris.xpbd') -PathType Leaf)) { throw 'Missing art/social/Lara17.iris.xpbd' }
        if (!(Test-Path -LiteralPath (Join-Path $Repo 'art/social/Lara17.iris.drape') -PathType Leaf)) { throw 'Missing art/social/Lara17.iris.drape' }
        if (!(Test-Path -LiteralPath (Join-Path $Repo 'art/social/Lara17.intello.xpbd') -PathType Leaf)) { throw 'Missing art/social/Lara17.intello.xpbd' }
        if (!(Test-Path -LiteralPath (Join-Path $Repo 'art/social/Lara17.intello.drape') -PathType Leaf)) { throw 'Missing art/social/Lara17.intello.drape' }
        if (!(Test-Path -LiteralPath (Join-Path $Repo 'art/social/Lara17.artiste.xpbd') -PathType Leaf)) { throw 'Missing art/social/Lara17.artiste.xpbd' }
        if (!(Test-Path -LiteralPath (Join-Path $Repo 'art/social/Lara17.artiste.drape') -PathType Leaf)) { throw 'Missing art/social/Lara17.artiste.drape' }
        if (!(Test-Path -LiteralPath (Join-Path $Repo 'art/social/Lara17.lagon.xpbd') -PathType Leaf)) { throw 'Missing art/social/Lara17.lagon.xpbd' }
        if (!(Test-Path -LiteralPath (Join-Path $Repo 'art/social/Lara17.cerise.xpbd') -PathType Leaf)) { throw 'Missing art/social/Lara17.cerise.xpbd' }
        Write-Host 'Lara 17 | A saute, Start alterne marche / freeze. L3 remet Lara debout et lui renfile sa tenue. R3 vol. Y gamepad demarre la telemetrie, Y a nouveau ecrit et ouvre le TXT.'
        Write-Host 'Marche | Stick gauche pour avancer. Stick droit pour regarder, maintenir en butee pour tourner.'
        Write-Host 'Stick droit | Haut pour les pointes, diagonale haute pour pivoter. Bas pour accroupie / quatre pattes / ramper. Haut pour remonter.'
        Write-Host 'Back change de page | haut / bas, bouche / sourcils, vent / pluie, pose / limites, souffle.'
        Write-Host 'Brume realHD au depart | Menu tenue ouvert, gauche pour Cote Cerise puis Tee Lagon. Haut / bas pour le bas.'
        Write-Host 'Menu ferme | Gauche Lara17, droite Lara18. Back ouvre le menu. Quest X posture, Y capture, gachette analogique pour contact textile, poignee pour saisir et relacher.'
        $game=Start-Process -FilePath $Exe -WorkingDirectory $Bin -ArgumentList @('--interactive') -Wait -PassThru
        $code=$game.ExitCode
        Get-Content -LiteralPath $env:OASIS_SOCIAL_GPU_LOG | Where-Object { $_ -notlike 'xpbd *' } | ForEach-Object { Write-Host $_ }
        $samples = @{}
        $stages = @{}
        $culture = [Globalization.CultureInfo]::InvariantCulture
        foreach ($line in [System.IO.File]::ReadLines($env:OASIS_SOCIAL_GPU_LOG)) {
            if ($line -notlike 'xpbd *') { continue }
            $fields = @{}
            foreach ($word in $line.Split(' ')) {
                $pair = $word -split '=',2
                if ($pair.Count -eq 2) { $fields[$pair[0]]=$pair[1] }
            }
            if ($fields.ContainsKey('total_ms')) {
                $key = 'outfit={0}' -f $fields.outfit
                if (!$samples.ContainsKey($key)) {
                    $samples[$key]=[System.Collections.Generic.List[double]]::new()
                    $stages[$key]=@{}
                    foreach ($metric in 'surface_ms','cloth_gpu_ms','finish_ms','drawn','triangles','broken') {
                        $stages[$key][$metric]=[System.Collections.Generic.List[double]]::new()
                    }
                }
                foreach ($metric in $stages[$key].Keys) {
                    $stages[$key][$metric].Add([double]::Parse($fields[$metric],$culture))
                }
                $samples[$key].Add([double]::Parse($fields.total_ms,$culture))
            }
        }
        foreach ($name in $samples.Keys) {
            $a=$samples[$name]
            $a.Sort()
            $stats = foreach ($metric in 'surface_ms','cloth_gpu_ms','finish_ms','drawn','triangles','broken') {
                $values=$stages[$name][$metric]
                $values.Sort()
                $median=$values[[math]::Ceiling($values.Count/2)-1]
                $p95=$values[[math]::Ceiling($values.Count*0.95)-1]
                if ($metric -like '*_ms') { '{0}={1:F3}/{2:F3}' -f $metric,$median,$p95 }
                elseif ($metric -eq 'broken') { 'broken_max={0}' -f $values[-1] }
                else { '{0}={1}' -f $metric,$median }
            }
            Write-Host ("Clothe01 {0} median/p95 {1}" -f $name,($stats -join ' '))
            Write-Host ("Clothe01 {0} n={1} GPU ms median={2:F3} p95={3:F3} max={4:F3}" -f $name,$a.Count,$a[[math]::Ceiling($a.Count/2)-1],$a[[math]::Ceiling($a.Count*0.95)-1],$a[$a.Count-1])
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
