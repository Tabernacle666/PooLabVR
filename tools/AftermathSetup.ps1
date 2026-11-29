# Explicit opt-in NVIDIA crash monitor setup. Never change driver settings.
param([ValidateSet('Setup','Check')][string]$Action='Check')
$ErrorActionPreference='Stop'
try {
    $crash=$env:OASIS_AFTERMATH_DIR
    $debug=$env:OASIS_AFTERMATH_DEBUG_DIR
    if (!$crash -or !$debug) {throw 'Use aftermath.bat to provide dedicated dump directories.'}
    foreach ($dir in @($crash,$debug)) {New-Item -ItemType Directory -Path $dir -Force | Out-Null}
    $running=@(Get-Process -Name 'nv-aftermath-monitor' -ErrorAction SilentlyContinue)
    if (!$running.Count) {
        $candidates=@()
        if ($env:OASIS_AFTERMATH_MONITOR) {$candidates+=$env:OASIS_AFTERMATH_MONITOR}
        $cmd=Get-Command nv-aftermath-monitor.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($cmd) {$candidates+=$cmd.Source}
        $parents=@($env:ProgramW6432,$env:ProgramFiles,[Environment]::GetEnvironmentVariable('ProgramFiles(x86)')) | Where-Object {$_} | Select-Object -Unique
        foreach ($parent in $parents) {
            $vendor=Join-Path $parent 'NVIDIA Corporation'
            if (Test-Path -LiteralPath $vendor -PathType Container) {
                foreach ($install in @(Get-ChildItem -LiteralPath $vendor -Directory -ErrorAction SilentlyContinue | Where-Object {$_.Name -match '(?i)Nsight.*(Graphics|Aftermath)'} | Sort-Object LastWriteTime -Descending)) {
                    $candidates+=(Join-Path $install.FullName 'host\windows-desktop-nomad-x64\nv-aftermath-monitor.exe')
                    $candidates+=(Join-Path $install.FullName 'nv-aftermath-monitor.exe')
                }
            }
        }
        $monitor=$null
        foreach ($candidate in ($candidates | Select-Object -Unique)) {
            if (!(Test-Path -LiteralPath $candidate -PathType Leaf)) {continue}
            $signature=Get-AuthenticodeSignature -LiteralPath $candidate
            if ($signature.Status -eq 'Valid' -and $signature.SignerCertificate.Subject -match '(?i)NVIDIA') {$monitor=$candidate;break}
        }
        if (!$monitor) {
            Write-Host 'NVIDIA Nsight Aftermath Monitor introuvable (ou signature non valide).'
            Write-Host 'Installer Nsight Graphics : https://developer.nvidia.com/nsight-graphics/get-started'
            Write-Host 'Si installe ailleurs : definir OASIS_AFTERMATH_MONITOR vers nv-aftermath-monitor.exe.'
            exit 2
        }
        $p=Start-Process -FilePath $monitor -ArgumentList @('--crashdump-dir',('"'+$crash+'"'),'--debuginfo-dir',('"'+$debug+'"')) -PassThru
        for ($i=0;$i -lt 30;$i++) {
            $running=@(Get-Process -Name 'nv-aftermath-monitor' -ErrorAction SilentlyContinue)
            if ($running.Count) {break}
            Start-Sleep -Milliseconds 200
        }
        if (!$running.Count) {throw 'Monitor did not remain active.'}
    }
    Write-Host "Aftermath Monitor : PID $($running.Id -join ', ')"
    Write-Host "Crash dump directory : $crash"
    Write-Host "Debug info directory : $debug"
    if ($Action -eq 'Setup') {
        Write-Host 'Zone de notification Windows : Nsight Aftermath Monitor > Settings.'
        Write-Host 'General : verifier les deux dossiers ci-dessus. Aftermath : Whitelist, ajouter OASIS.exe.'
        Write-Host 'Premier essai : options supplementaires desactivees. Appliquer (UAC si demande).'
        Write-Host 'Ensuite lancer aftermath.bat. Retirer OASIS de la whitelist avant un run normal.'
    } else {
        Write-Host 'Monitor actif. La whitelist et les dossiers doivent avoir ete configures via aftermath.bat setup.'
    }
    exit 0
} catch {Write-Host "[AFTERMATH] $($_.Exception.Message)";exit 2}
