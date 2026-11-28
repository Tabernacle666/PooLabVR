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

function Invoke-OasisNsightAttempt {
    param([string]$Nsys,[string]$Exe,[string]$Bin,[string]$Folder,[string]$TraceMode='dx12-wddm',[string]$Subdir='nsight')
    $dir = Join-Path $Folder $Subdir
    New-Item -ItemType Directory -Path $dir -Force | Out-Null
    $base = Join-Path $dir 'OASIS'
    $report = "$base.nsys-rep"
    $sqlite = "$base.sqlite"
    $meta = [ordered]@{status='not_started';tool='Nsight Systems';trace_mode=$TraceMode;directory=$Subdir;version=$null;arguments=@();omitted_options=@();trace_sources=@();profiler_exit_code=1;report=$null;report_bytes=$null;report_sha256=$null;sqlite=$null;export_exit_code=$null;started_utc=(Get-Date).ToUniversalTime().ToString('o');ended_utc=$null}
    try {
        # Inspect the installed CLI, not the latest online manual. Keep the full
        # capability list locally and record every omitted option in session.json.
        $v = Start-Process -FilePath $Nsys -WorkingDirectory $Bin -ArgumentList @('--version') -RedirectStandardOutput (Join-Path $dir 'version.stdout.txt') -RedirectStandardError (Join-Path $dir 'version.stderr.txt') -Wait -PassThru
        $meta.version = ((Get-Content -LiteralPath (Join-Path $dir 'version.stdout.txt') -Raw) + ' ' + (Get-Content -LiteralPath (Join-Path $dir 'version.stderr.txt') -Raw)).Trim()
        $h = Start-Process -FilePath $Nsys -WorkingDirectory $Bin -ArgumentList @('profile','--help') -RedirectStandardOutput (Join-Path $dir 'help.stdout.txt') -RedirectStandardError (Join-Path $dir 'help.stderr.txt') -Wait -PassThru
        $helpText = (Get-Content -LiteralPath (Join-Path $dir 'help.stdout.txt') -Raw) + ' ' + (Get-Content -LiteralPath (Join-Path $dir 'help.stderr.txt') -Raw)
        if ($h.ExitCode -ne 0 -or $helpText -notmatch '(?<![\w-])--trace(?![\w-])') {throw 'Impossible de lire les options du CLI Nsight installe.'}
        # First isolate DX12 from the OpenXR injection path. The default is
        # intentionally lighter than the previous 2024.4.2 capture.
        $traces = @('wddm')
        if ($TraceMode -ne 'wddm-only') { $traces = @('dx12','wddm') }
        if ($TraceMode -eq 'full') {
            foreach ($t in @('dx12-annotations','openxr','openxr-annotations','nvtx')) {
                if ($helpText -match ('(?<![\w-])' + [regex]::Escape($t) + '(?![\w-])') -and ($t -ne 'openxr-annotations' -or $traces -contains 'openxr')) {$traces += $t}
                else {$meta.omitted_options += ('trace:'+$t)}
            }
        } else { $meta.omitted_options += @('trace:openxr (isolation)','trace:openxr-annotations (isolation)','trace:dx12-annotations (isolation)','trace:nvtx (isolation)') }
        $meta.trace_sources = $traces
        $args = @('profile',('--trace='+($traces -join ',')))
        $optional = @('--sample=none','--cpuctxsw=system-wide','--wddm-memory-trace=false','--wddm-additional-events=true','--wait=primary')
        if ($TraceMode -ne 'wddm-only') {$optional += @('--dx12-wait-calls=true','--dx12-gpu-workload=batch')}
        if ($env:OASIS_NSYS_GPU_METRICS -eq '1' -and $TraceMode -ne 'wddm-only') {$optional += @('--gpu-metrics-devices=all','--gpu-metrics-frequency=1000')}
        foreach ($arg in $optional) {
            $flag = ($arg -split '=',2)[0]
            if ($helpText -match ('(?<![\w-])'+[regex]::Escape($flag)+'(?![\w-])')) {$args += $arg}
            else {$meta.omitted_options += $arg}
        }
        $args += @('--output',('"' + $base + '"'),('"' + $Exe + '"'),'--interactive','--diagnostic',('"' + $Folder + '"'))
        $meta.arguments = $args
        Write-Host "Nsight : $($meta.version)"
        if ($meta.omitted_options.Count) {Write-Host "Options non annoncees par le CLI : $($meta.omitted_options -join ', ')"}
    } catch {
        $meta.status = 'preflight_failed'
        $meta['error'] = $_.Exception.Message
        $meta.ended_utc = (Get-Date).ToUniversalTime().ToString('o')
        Write-Host "Nsight : $($_.Exception.Message)"
        return $meta
    }
    $smi = Get-Command nvidia-smi.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($smi) {
        try { & $smi.Source '--query-gpu=name,driver_version,memory.total,memory.used,temperature.gpu,pstate' '--format=csv' 2>&1 | Out-File -LiteralPath (Join-Path $dir 'gpu-before.txt') -Encoding utf8 } catch { Write-Host "nvidia-smi : $($_.Exception.Message)" }
    }
    Write-Host "Nsight Systems : $Nsys"
    Write-Host "Capture complete du lancement a la sortie : $report"
    try {
        $p = Start-Process -FilePath $Nsys -WorkingDirectory $Bin -ArgumentList $args -RedirectStandardOutput (Join-Path $dir 'profile.stdout.txt') -RedirectStandardError (Join-Path $dir 'profile.stderr.txt') -Wait -PassThru
        $meta.profiler_exit_code = $p.ExitCode
        $meta.status = 'profiler_failed'
        if (Test-Path -LiteralPath $report -PathType Leaf) {
            $meta.report = "$Subdir/OASIS.nsys-rep"
            $meta.report_bytes = (Get-Item -LiteralPath $report).Length
            $meta.report_sha256 = (Get-FileHash -LiteralPath $report -Algorithm SHA256).Hash
            if ($p.ExitCode -eq 0 -and $meta.report_bytes -gt 0) { $meta.status = 'captured' } else { $meta.status = 'partial_report' }
            # Export after OASIS exits; never put the heavy SQLite/report in Git.
            try {
                $export = Start-Process -FilePath $Nsys -WorkingDirectory $Bin -ArgumentList @('export','--type=sqlite','--output',('"' + $sqlite + '"'),('"' + $report + '"')) -RedirectStandardOutput (Join-Path $dir 'export.stdout.txt') -RedirectStandardError (Join-Path $dir 'export.stderr.txt') -Wait -PassThru
                $meta.export_exit_code = $export.ExitCode
                if ($export.ExitCode -eq 0 -and (Test-Path -LiteralPath $sqlite -PathType Leaf)) { $meta.sqlite = "$Subdir/OASIS.sqlite" }
            } catch { Write-Host "Export Nsight : $($_.Exception.Message)" }
        }
        $meta['oasis_log_present'] = (Test-Path -LiteralPath (Join-Path $Folder 'OASIS.log') -PathType Leaf)
        if (!$meta.oasis_log_present -and $meta.status -eq 'captured') {$meta.status='partial_report'}
        if ($meta.status -ne 'captured') { Write-Host "Capture non qualifiee. Lire $dir\profile.stderr.txt" }
    } catch {
        $meta.status = 'launch_failed'
        $meta['error'] = $_.Exception.Message
        Write-Host "Nsight : $($_.Exception.Message)"
    } finally {
        $meta.ended_utc = (Get-Date).ToUniversalTime().ToString('o')
    }
    return $meta
}

function Invoke-OasisNsight {
    param([string]$Nsys,[string]$Exe,[string]$Bin,[string]$Folder)
    $mode='dx12-wddm'
    if ($env:OASIS_NSYS_TRACE -eq 'full') {$mode='full'}
    if ($env:OASIS_NSYS_TRACE -eq 'wddm') {$mode='wddm-only'}
    $first=Invoke-OasisNsightAttempt -Nsys $Nsys -Exe $Exe -Bin $Bin -Folder $Folder -TraceMode $mode
    # Retry only if startup failed before creating any engine log. Preserve the
    # original report and never repeat an already-started benchmark.
    if ($mode -ne 'wddm-only' -and $first.status -notin @('captured','preflight_failed','launch_failed') -and !(Test-Path -LiteralPath (Join-Path $Folder 'OASIS.log'))) {
        Write-Host 'Echec avant journal OASIS : essai automatique WDDM seul, sans trace DX12/OpenXR.'
        $second=Invoke-OasisNsightAttempt -Nsys $Nsys -Exe $Exe -Bin $Bin -Folder $Folder -TraceMode 'wddm-only' -Subdir 'nsight-fallback'
        $second['first_attempt']=$first
        return $second
    }
    return $first
}

function Write-OasisNsightSqliteSummary {
    param([string]$Folder,$Profile)
    $target=Join-Path $Folder 'nsight-tables.log'
    $script=Join-Path $PSScriptRoot 'NsightSummary.py'
    $python=Get-Command python.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    $launcher=Get-Command py.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    $lines=@('Nsight SQLite summary (local, read-only)')
    $profiles=@()
    if ($Profile.first_attempt) {$profiles+=@($Profile.first_attempt)}
    $profiles+=@($Profile)
    foreach ($p in $profiles) {
        $lines+=@('',('attempt='+$p.trace_mode),('status='+$p.status))
        if (!$p.sqlite) {$lines+='no SQLite export';continue}
        $db=Join-Path $Folder $p.sqlite
        $exe=$null; $prefix=@()
        if ($launcher) {$exe=$launcher.Source;$prefix=@('-3')}
        elseif ($python -and $python.Source -notlike '*\WindowsApps\*') {$exe=$python.Source}
        if (!$exe) {$lines+='Python absent : SQLite conserve localement';continue}
        try {
            $old=$ErrorActionPreference
            try {$ErrorActionPreference='Continue'; $result=@(& $exe @prefix $script $db 2>&1); $rc=$LASTEXITCODE} finally {$ErrorActionPreference=$old}
            $lines+=@($result | ForEach-Object {$_.ToString()})
            if ($rc -ne 0) {$lines+=('summary_exit='+$rc)}
        } catch {$lines+=('summary_error='+$_.Exception.Message)}
    }
    $lines | Set-Content -LiteralPath $target -Encoding UTF8
}
