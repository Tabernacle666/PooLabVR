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
    param([string]$Nsys,[string]$Exe,[string]$Bin,[string]$Folder,[string]$CaptureProfile='nsight-metrics')
    $dir=Join-Path $Folder 'nsight'
    New-Item -ItemType Directory -Path $dir -Force | Out-Null
    $meta=[ordered]@{status='not_started';tool='Nsight Systems';version=(Get-OasisNsysVersion $Nsys).ToString();trace_mode=$CaptureProfile;directory='nsight';trace_sources=@();profile=$CaptureProfile;omitted_options=@();profiler_exit_code=$null;application_exit_code=$null;report=$null;report_bytes=$null;sqlite=$null;started_utc=(Get-Date).ToUniversalTime().ToString('o');ended_utc=$null}
    $meta.trace_sources=if ($CaptureProfile -eq 'nsight-wddm') {@('wddm')} else {@('gpu-metrics')}
    $collector=$null
    try {
        # Only this independent ETW collector is elevated; never launch OASIS
        # from nsys, and never inject DX12/OpenXR into OASIS.
        $worker=Join-Path $PSScriptRoot 'NsightPassive.ps1'
        $workerArgs=@('-NoProfile','-ExecutionPolicy','Bypass','-File',('"'+$worker+'"'),'-Nsys',('"'+$Nsys+'"'),'-Folder',('"'+$Folder+'"'),'-LauncherId',"$PID",'-CaptureProfile',$CaptureProfile)
        $collector=Start-Process -FilePath powershell.exe -Verb RunAs -ArgumentList $workerArgs -WorkingDirectory $Bin -PassThru
    } catch {
        $meta['error']='Collector: '+$_.Exception.Message
        Write-Host "Collecteur non disponible : $($_.Exception.Message). OASIS sera lance normalement."
    }
    if ($collector) {
        # Preflight handshake only, not the application startup budget.
        $ready=Join-Path $dir 'collector.ready'
        $deadline=[DateTime]::UtcNow.AddSeconds(60)
        while (!(Test-Path -LiteralPath $ready) -and !$collector.HasExited -and [DateTime]::UtcNow -lt $deadline) {Start-Sleep -Milliseconds 200}
        $meta['collector_ready_before_launch']=(Test-Path -LiteralPath $ready)
        if (!$meta.collector_ready_before_launch) {Write-Host 'Collecteur non pret : lancement normal, couverture incomplete.'}
    }
    try {
        Write-Host 'Lancement direct OASIS (sans injection Nsight).'
        $meta['application_start_utc']=[DateTime]::UtcNow.ToString('o')
        $clock=[Diagnostics.Stopwatch]::StartNew()
        $p=Start-Process -FilePath $Exe -WorkingDirectory $Bin -ArgumentList @('--interactive','--diagnostic',('"'+$Folder+'"')) -PassThru
        $meta['application_pid']=$p.Id
        $p.Id | Set-Content -LiteralPath (Join-Path $dir 'application.pid') -Encoding ASCII
        # Real elapsed counter; do not invent a percentage from buffered logs.
        $next=0
        while (!$p.WaitForExit(1000)) {
            if ($clock.Elapsed.TotalSeconds -ge $next) {
                $elapsed=[int][Math]::Floor($clock.Elapsed.TotalSeconds)
                $state=if (Test-Path -LiteralPath (Join-Path $dir 'capture.cutoff')) {'limite collecteur atteinte'} elseif ($meta.collector_ready_before_launch -and !$collector.HasExited) {'collecte demandee'} else {'collecte non confirmee'}
                Write-Host ('OASIS {0}s / reference ~187s (LOD 86s inclus) | {1}' -f $elapsed,$state)
                $next=$elapsed+10
            }
        }
        $clock.Stop()
        $meta['application_seconds']=[Math]::Round($clock.Elapsed.TotalSeconds,3)
        $meta['application_end_utc']=[DateTime]::UtcNow.ToString('o')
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
    $log=Join-Path $Folder 'OASIS.log'
    $meta['oasis_log_present']=(Test-Path -LiteralPath $log -PathType Leaf)
    $meta['lod_complete']=$false
    $meta['lod_segments']=0
    if ($meta.oasis_log_present -and $env:OASIS_SESSION_MODE -eq 'lod') {
        $meta.lod_complete=[bool](Select-String -LiteralPath $log -Pattern '^lod_result=complete\s*$' -Quiet)
        $meta.lod_segments=@(Select-String -LiteralPath $log -Pattern '^lod_segment_end block=\d+ segment=\d+ submitted=[1-9]\d*').Count
    }
    $stopFile=Join-Path $dir 'collector.stop-utc'
    $meta['coverage_complete']=$false
    if ($meta.collector_ready_before_launch -and $meta.collector -and $meta.collector.status -eq 'finished' -and (Test-Path -LiteralPath $stopFile) -and $meta.application_end_utc) {
        $meta.coverage_complete=([datetime]::Parse((Get-Content -LiteralPath $stopFile -Raw)).ToUniversalTime() -ge [datetime]::Parse($meta.application_end_utc).ToUniversalTime())
    }
    if ($meta.profiler_exit_code -eq 0 -and $meta.report_bytes -gt 0 -and $meta.coverage_complete) {$meta.status='captured'}
    elseif ($meta.report_bytes -gt 0) {$meta.status='partial_report'}
    else {$meta.status='capture_unavailable'}
    # The compact statistics are computed on the ordinary desktop token
    # after the collector exits, never during the measured application run.
    $metricDb=Join-Path $dir 'gpu-metrics.sqlite'
    $metricLog=Join-Path $Folder 'nsight-metrics.log'
    if (Test-Path -LiteralPath $metricDb -PathType Leaf) {
        try {
            $python=Get-Command python.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
            $py=Get-Command py.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
            $summaryScript=Join-Path $PSScriptRoot 'NsightGpuMetrics.py'
            $savedPreference=$ErrorActionPreference
            try {
                $ErrorActionPreference='Continue'
                if ($py) {$lines=@(& $py.Source -3 $summaryScript $metricDb 2>&1)}
                elseif ($python) {$lines=@(& $python.Source $summaryScript $metricDb 2>&1)}
                else {throw 'Python 3 not available'}
                $summaryExit=$LASTEXITCODE
            } finally {$ErrorActionPreference=$savedPreference}
            $lines | ForEach-Object {$_.ToString()} | Set-Content -LiteralPath $metricLog -Encoding UTF8
            $meta['metric_summary_exit_code']=$summaryExit
            $meta['metric_summary_present']=($summaryExit -eq 0)
        } catch {$meta['metric_summary_error']=$_.Exception.Message}
    }
    $meta['envelope_coverage_complete']=$meta.coverage_complete
    if ($CaptureProfile -eq 'nsight-metrics') {
        $meta['sample_coverage_complete']=$false
        $survey=Join-Path $dir 'survey.stdout.txt'
        if ($meta.metric_summary_present -and (Test-Path -LiteralPath $survey)) {
            $firstLine=Get-Content -LiteralPath $metricLog -TotalCount 1
            $reportText=Get-Content -LiteralPath $survey -Raw
            if ($firstLine -match 'samples=(\d+) first_ns=(\d+) last_ns=(\d+)') {
                $first=[double]$Matches[2]/1e9;$last=[double]$Matches[3]/1e9
                $meta['first_sample_s']=$first;$meta['last_sample_s']=$last
                if ($reportText -match 'Duration \(s\):\s*([\d.]+)') {
                    $duration=[double]::Parse($Matches[1],[Globalization.CultureInfo]::InvariantCulture)
                    $meta['report_duration_s']=$duration
                    $meta.sample_coverage_complete=($first -le 2 -and $last -ge ($duration-2))
                }
            }
        }
        $meta.coverage_complete=($meta.envelope_coverage_complete -and $meta.sample_coverage_complete)
        if (!$meta.coverage_complete -and $meta.status -eq 'captured') {$meta.status='partial_report'}
    }
    $meta['engine_complete']=($meta.application_exit_code -eq 0 -and $meta.oasis_log_present -and ($env:OASIS_SESSION_MODE -ne 'lod' -or ($meta.lod_complete -and $meta.lod_segments -eq 20)))
    $meta.ended_utc=(Get-Date).ToUniversalTime().ToString('o')
    return $meta
}
