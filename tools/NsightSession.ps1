# External profiler only. Do not modify the OASIS renderer.
function Get-OasisNsysVersion([string]$Path) {
    $old=$ErrorActionPreference
    try {
        $ErrorActionPreference='Continue'
        $out=(& $Path --version 2>$null | Out-String)
        if ($LASTEXITCODE -eq 0 -and $out -match '(\d{4}\.\d+\.\d+)') { return [version]$Matches[1] }
    } catch {} finally { $ErrorActionPreference=$old }
    return $null
}

function Find-OasisNsys {
    param([version]$Minimum = [version]'2026.6.1')
    if ($env:OASIS_NSYS_EXE) {
        if (!(Test-Path -LiteralPath $env:OASIS_NSYS_EXE -PathType Leaf)) { throw 'OASIS_NSYS_EXE introuvable.' }
        $p=(Resolve-Path -LiteralPath $env:OASIS_NSYS_EXE).Path
        $v=Get-OasisNsysVersion $p
        if (!$v -or $v -lt $Minimum) {throw "OASIS_NSYS_EXE : version $v trop ancienne, minimum $Minimum. Retirer la surcharge."}
        return $p
    }
    $candidates=@(Get-Command nsys.exe -CommandType Application -All -ErrorAction SilentlyContinue | ForEach-Object {$_.Source})
    $roots=@($env:ProgramFiles,$env:ProgramW6432,${env:ProgramFiles(x86)}) | Where-Object {$_} | Select-Object -Unique
    foreach ($root in $roots) {
        foreach ($vendor in @('NVIDIA Corporation','NVIDIA','NVIDIA GPU Computing Toolkit')) {
            $base=Join-Path $root $vendor
            if (!(Test-Path -LiteralPath $base)) {continue}
            $candidates+=@(Get-ChildItem -LiteralPath $base -Directory -ErrorAction SilentlyContinue | Where-Object {$_.Name -like '*Nsight Systems*'} | ForEach-Object {
                Get-ChildItem -LiteralPath $_.FullName -Filter nsys.exe -File -Recurse -ErrorAction SilentlyContinue | ForEach-Object {$_.FullName}
            })
        }
    }
    foreach ($key in @('HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\*','HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\*')) {
        $candidates+=@(Get-ItemProperty $key -ErrorAction SilentlyContinue | Where-Object {$_.DisplayName -like '*Nsight Systems*' -and $_.InstallLocation -and (Test-Path -LiteralPath $_.InstallLocation)} | ForEach-Object {
            Get-ChildItem -LiteralPath $_.InstallLocation -Filter nsys.exe -File -Recurse -ErrorAction SilentlyContinue | ForEach-Object {$_.FullName}
        })
    }
    $versions=@(foreach ($p in ($candidates | Where-Object {$_} | Select-Object -Unique)) {
        $v=Get-OasisNsysVersion $p
        if ($v) {[pscustomobject]@{path=$p;version=$v}}
    })
    $found=$versions | Where-Object {$_.version -ge $Minimum} | Sort-Object version -Descending | Select-Object -First 1
    if ($found) {return $found.path}
    $old=$versions | Sort-Object version -Descending | Select-Object -First 1
    if ($old) {throw "Nsight Systems $($old.version) trop ancien ; minimum $Minimum."}
    throw "Nsight Systems $Minimum ou plus recent absent."
}

function Invoke-OasisNsight {
    param([string]$Nsys,[string]$Exe,[string]$Bin,[string]$Folder)
    $dir=Join-Path $Folder 'nsight'
    New-Item -ItemType Directory -Path $dir -Force | Out-Null
    $meta=[ordered]@{status='not_started';tool='Nsight Systems';version=(Get-OasisNsysVersion $Nsys).ToString();trace_mode='passive-wddm';directory='nsight';trace_sources=@('wddm');omitted_options=@();profiler_exit_code=$null;application_exit_code=$null;report=$null;report_bytes=$null;sqlite=$null;started_utc=(Get-Date).ToUniversalTime().ToString('o');ended_utc=$null}
    $collector=$null
    try {
        # Only this independent ETW collector is elevated; never launch OASIS
        # from nsys, and never inject DX12/OpenXR into OASIS.
        $worker=Join-Path $PSScriptRoot 'NsightPassive.ps1'
        $workerArgs=@('-NoProfile','-ExecutionPolicy','Bypass','-File',('"'+$worker+'"'),'-Nsys',('"'+$Nsys+'"'),'-Folder',('"'+$Folder+'"'))
        $collector=Start-Process -FilePath powershell.exe -Verb RunAs -ArgumentList $workerArgs -WorkingDirectory $Bin -PassThru
    } catch {
        $meta['error']='Collector: '+$_.Exception.Message
        Write-Host "Collecteur non disponible : $($_.Exception.Message). OASIS sera lance normalement."
    }
    try {
        Write-Host 'Lancement direct OASIS (sans injection Nsight).'
        $p=Start-Process -FilePath $Exe -WorkingDirectory $Bin -ArgumentList @('--interactive','--diagnostic',('"'+$Folder+'"')) -PassThru
        $meta['application_pid']=$p.Id
        $p.Id | Set-Content -LiteralPath (Join-Path $dir 'application.pid') -Encoding ASCII
        $p.WaitForExit()
        $p.Refresh()
        $meta.application_exit_code=$p.ExitCode
    } catch {
        $meta['application_error']=$_.Exception.Message
        Write-Host "Lancement OASIS : $($_.Exception.Message)"
    } finally {
        # Allows collector to skip its capture if application exited early.
        New-Item -ItemType File -Path (Join-Path $dir 'application.done') -Force | Out-Null
    }
    if ($collector) {
        try {
            if (!$collector.WaitForExit(120000)) {
                $meta['collector_wait_timeout']=$true
                Write-Host 'Collecteur encore en traitement. Rapport local conserve ; aucun processus tiers termine.'
            }
        } catch {$meta['collector_wait_error']=$_.Exception.Message}
    }
    $result=Join-Path $dir 'collector.json'
    if (Test-Path -LiteralPath $result -PathType Leaf) {
        try {
            $c=Get-Content -LiteralPath $result -Raw | ConvertFrom-Json
            $meta['collector']=$c
            $meta.profiler_exit_code=$c.exit_code
        } catch {$meta['collector_result_error']=$_.Exception.Message}
    }
    $report=Join-Path $dir 'OASIS.nsys-rep'
    if (Test-Path -LiteralPath $report -PathType Leaf) {
        $meta.report='nsight/OASIS.nsys-rep'
        $meta.report_bytes=(Get-Item -LiteralPath $report).Length
    }
    $meta['oasis_log_present']=(Test-Path -LiteralPath (Join-Path $Folder 'OASIS.log') -PathType Leaf)
    if ($meta.application_exit_code -eq 0 -and $meta.oasis_log_present -and $meta.profiler_exit_code -eq 0 -and $meta.report_bytes -gt 0) {$meta.status='captured'}
    elseif ($meta.report_bytes -gt 0) {$meta.status='partial_report'}
    else {$meta.status='capture_unavailable'}
    $meta.ended_utc=(Get-Date).ToUniversalTime().ToString('o')
    return $meta
}
