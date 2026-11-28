# Optional external profiler. No SDK injection or code changes in the OASIS renderer.
function Find-OasisNsys {
    if ($env:OASIS_NSYS_EXE) {
        if (!(Test-Path -LiteralPath $env:OASIS_NSYS_EXE -PathType Leaf)) { throw 'OASIS_NSYS_EXE ne designe pas un executable existant.' }
        return (Resolve-Path -LiteralPath $env:OASIS_NSYS_EXE).Path
    }
    $cmd = Get-Command nsys.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($cmd) { return $cmd.Source }
    $roots = @($env:ProgramFiles, $env:ProgramW6432, ${env:ProgramFiles(x86)}) | Where-Object { $_ } | Select-Object -Unique
    $candidates = foreach ($root in $roots) {
        foreach ($vendor in @('NVIDIA Corporation','NVIDIA','NVIDIA GPU Computing Toolkit')) {
            $base = Join-Path $root $vendor
            if (!(Test-Path -LiteralPath $base)) { continue }
            Get-ChildItem -LiteralPath $base -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -like '*Nsight Systems*' } | ForEach-Object {
                Get-ChildItem -LiteralPath $_.FullName -Filter nsys.exe -File -Recurse -ErrorAction SilentlyContinue
            }
        }
    }
    $found = $candidates | Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if ($found) { return $found.FullName }
    throw 'Nsight Systems absent : installer https://developer.nvidia.com/nsight-systems/get-started puis definir OASIS_NSYS_EXE si necessaire. Aucun run non instrumente de substitution.'
}

function Invoke-OasisNsight {
    param([string]$Nsys,[string]$Exe,[string]$Bin,[string]$Folder)
    $dir = Join-Path $Folder 'nsight'
    New-Item -ItemType Directory -Path $dir -Force | Out-Null
    $base = Join-Path $dir 'OASIS'
    $report = "$base.nsys-rep"
    $sqlite = "$base.sqlite"
    $meta = [ordered]@{status='not_started';tool='Nsight Systems';version=$null;arguments=@();omitted_options=@();trace_sources=@();profiler_exit_code=1;report=$null;report_bytes=$null;report_sha256=$null;sqlite=$null;export_exit_code=$null;started_utc=(Get-Date).ToUniversalTime().ToString('o');ended_utc=$null}
    try {
        # Inspect the installed CLI, not the latest online manual. Keep the full
        # capability list locally and record every omitted option in session.json.
        $v = Start-Process -FilePath $Nsys -WorkingDirectory $Bin -ArgumentList @('--version') -RedirectStandardOutput (Join-Path $dir 'version.stdout.txt') -RedirectStandardError (Join-Path $dir 'version.stderr.txt') -Wait -PassThru
        $meta.version = ((Get-Content -LiteralPath (Join-Path $dir 'version.stdout.txt') -Raw) + ' ' + (Get-Content -LiteralPath (Join-Path $dir 'version.stderr.txt') -Raw)).Trim()
        $h = Start-Process -FilePath $Nsys -WorkingDirectory $Bin -ArgumentList @('profile','--help') -RedirectStandardOutput (Join-Path $dir 'help.stdout.txt') -RedirectStandardError (Join-Path $dir 'help.stderr.txt') -Wait -PassThru
        $helpText = (Get-Content -LiteralPath (Join-Path $dir 'help.stdout.txt') -Raw) + ' ' + (Get-Content -LiteralPath (Join-Path $dir 'help.stderr.txt') -Raw)
        if ($h.ExitCode -ne 0 -or $helpText -notmatch '(?<![\w-])--trace(?![\w-])') {throw 'Impossible de lire les options du CLI Nsight installe.'}
        $traces = @('dx12','wddm')
        foreach ($t in @('dx12-annotations','openxr','openxr-annotations','nvtx')) {
            if ($helpText -match ('(?<![\w-])' + [regex]::Escape($t) + '(?![\w-])') -and ($t -ne 'openxr-annotations' -or $traces -contains 'openxr')) {$traces += $t}
            else {$meta.omitted_options += ('trace:'+$t)}
        }
        $meta.trace_sources = $traces
        $args = @('profile',('--trace='+($traces -join ',')))
        # Extended WDDM and memory-only tracing are mutually exclusive on
        # versions exposing the new memory selector. Prefer queue/paging events.
        $optional = @('--dx12-wait-calls=true','--dx12-gpu-workload=batch','--wddm-memory-trace=false','--wddm-additional-events=true','--wait=primary')
        if ($env:OASIS_NSYS_GPU_METRICS -eq '1') { $optional += @('--gpu-metrics-devices=all','--gpu-metrics-frequency=1000') }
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
            $meta.report = 'nsight/OASIS.nsys-rep'
            $meta.report_bytes = (Get-Item -LiteralPath $report).Length
            $meta.report_sha256 = (Get-FileHash -LiteralPath $report -Algorithm SHA256).Hash
            if ($p.ExitCode -eq 0 -and $meta.report_bytes -gt 0) { $meta.status = 'captured' } else { $meta.status = 'partial_report' }
            # Export after OASIS exits; never put the heavy SQLite/report in Git.
            try {
                $export = Start-Process -FilePath $Nsys -WorkingDirectory $Bin -ArgumentList @('export','--type=sqlite','--output',('"' + $sqlite + '"'),('"' + $report + '"')) -RedirectStandardOutput (Join-Path $dir 'export.stdout.txt') -RedirectStandardError (Join-Path $dir 'export.stderr.txt') -Wait -PassThru
                $meta.export_exit_code = $export.ExitCode
                if ($export.ExitCode -eq 0 -and (Test-Path -LiteralPath $sqlite -PathType Leaf)) { $meta.sqlite = 'nsight/OASIS.sqlite' }
            } catch { Write-Host "Export Nsight : $($_.Exception.Message)" }
        }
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
