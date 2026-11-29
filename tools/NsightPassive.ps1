# Independent WDDM or hardware metrics, never both.
# The sentinel is the only nsys target. OASIS is launched by the normal user.
param([Parameter(Mandatory=$true)][string]$Folder,
      [string]$Nsys,[int]$LauncherId,[switch]$Sentinel,[string]$CaptureProfile='nsight-metrics')
$ErrorActionPreference='Stop'
$dir=Join-Path $Folder 'nsight'
$ready=Join-Path $dir 'collector.ready'
$done=Join-Path $dir 'application.done'
$cutoff=Join-Path $dir 'capture.cutoff'
if ($Sentinel) {
    # nsys starts collection before launching its target. This handshake is
    # emitted by that target, not merely by the collector PowerShell window.
    $clock=[Diagnostics.Stopwatch]::StartNew()
    [DateTime]::UtcNow.ToString('o') | Set-Content -LiteralPath $ready -Encoding ASCII
    while (!(Test-Path -LiteralPath $done)) {
        if (!(Get-Process -Id $LauncherId -ErrorAction SilentlyContinue)) {
            'launcher exited' | Set-Content -LiteralPath $cutoff -Encoding ASCII
            break
        }
        # NVIDIA does not officially support captures longer than 5 minutes.
        # This is a collector-only safety limit, never an OASIS timeout.
        if ($clock.Elapsed.TotalSeconds -ge 300) {
            '300 s Nsight safety limit' | Set-Content -LiteralPath $cutoff -Encoding ASCII
            break
        }
        Start-Sleep -Milliseconds 200
    }
    [DateTime]::UtcNow.ToString('o') | Set-Content -LiteralPath (Join-Path $dir 'collector.stop-utc') -Encoding ASCII
    exit 0
}

$meta=[ordered]@{status='preflight';exit_code=$null;arguments=@();start_utc=$null;end_utc=$null;error=$null;cutoff=$null;survey_exit_code=$null}
try {
    $helpOut=Join-Path $dir 'help.stdout.txt'
    $helpErr=Join-Path $dir 'help.stderr.txt'
    $h=Start-Process -FilePath $Nsys -ArgumentList @('profile','--help') -RedirectStandardOutput $helpOut -RedirectStandardError $helpErr -PassThru -Wait
    $help=(Get-Content -LiteralPath $helpOut -Raw)+' '+(Get-Content -LiteralPath $helpErr -Raw)
    if ($h.ExitCode -ne 0) {throw 'Nsight CLI capability check failed'}
    # Isolate hardware sampling from the WDDM capture that accompanied a
    # DEVICE_HUNG on the identical, normally working nice-run executable.
    $required=@('--trace','--sample','--cpuctxsw','--stop-on-exit','--wait')
    if ($CaptureProfile -eq 'nsight-metrics') {$required+=@('--gpu-metrics-devices','--gpu-metrics-frequency','--gpu-metrics-set')}
    foreach ($flag in $required) {
        if ($help -notmatch ('(?<![\w-])'+[regex]::Escape($flag)+'(?![\w-])')) {throw "Required CLI option missing: $flag"}
    }
    if ($CaptureProfile -eq 'nsight-wddm') {
        $profileArgs=@('profile','--trace=wddm','--sample=none','--cpuctxsw=none','--stop-on-exit=true','--wait=primary')
        foreach ($arg in @('--wddm-memory-trace=false','--wddm-additional-events=false')) {
            $flag=($arg -split '=',2)[0]
            if ($help -match ('(?<![\w-])'+[regex]::Escape($flag)+'(?![\w-])')) {$profileArgs+=$arg}
        }
    } else {
    $deviceOut=Join-Path $dir 'devices.stdout.txt'
    $deviceErr=Join-Path $dir 'devices.stderr.txt'
    $d=Start-Process -FilePath $Nsys -ArgumentList @('profile','--gpu-metrics-devices=help') -RedirectStandardOutput $deviceOut -RedirectStandardError $deviceErr -PassThru -Wait
    $deviceLines=@(Get-Content -LiteralPath $deviceOut)+@(Get-Content -LiteralPath $deviceErr)
    $device=$null
    foreach ($line in $deviceLines) {
        if ($line -match 'Some GPUs are not supported') {break}
        if ($line -match '^\s*(\d+):.*RTX\s+5060\s+Ti\b') {$device=$Matches[1];break}
    }
    if ($null -eq $device) {throw 'RTX 5060 Ti not found in supported GPU metrics devices; see devices.stdout.txt'}
    $meta['gpu_device']=$device
    $metricOut=Join-Path $dir 'metrics.stdout.txt'
    $metricErr=Join-Path $dir 'metrics.stderr.txt'
    $m=Start-Process -FilePath $Nsys -ArgumentList @('profile',('--gpu-metrics-devices='+$device),'--gpu-metrics-set=help') -RedirectStandardOutput $metricOut -RedirectStandardError $metricErr -PassThru -Wait
    $metricText=(Get-Content -LiteralPath $metricOut -Raw)+' '+(Get-Content -LiteralPath $metricErr -Raw)
    $set='gb20x-top'
    if ($metricText -notmatch '(?m)^\s*gb20x-top\s*:') {
        if ($metricText -match '(?m)^\s*gb20x\s*:') {$set='gb20x'}
        else {throw 'No Blackwell GPU metrics set advertised; see metrics.stdout.txt'}
    }
    $meta['gpu_metric_set']=$set
    $meta['gpu_frequency_hz']=100
    $profileArgs=@('profile','--trace=none','--sample=none','--cpuctxsw=none','--stop-on-exit=true','--wait=primary',('--gpu-metrics-devices='+$device),('--gpu-metrics-set='+$set),'--gpu-metrics-frequency=100')
    }
    foreach ($arg in @('--stats=false','--export=none')) {
        $flag=($arg -split '=',2)[0]
        if ($help -match ('(?<![\w-])'+[regex]::Escape($flag)+'(?![\w-])')) {$profileArgs+=$arg}
    }
    if (Test-Path -LiteralPath $done) {throw 'OASIS session ended before collector setup'}
    $profileArgs+=@('--output',('"'+(Join-Path $dir 'OASIS')+'"'),('"'+(Join-Path $PSHOME 'powershell.exe')+'"'),'-NoProfile','-ExecutionPolicy','Bypass','-File',('"'+$PSCommandPath+'"'),'-Folder',('"'+$Folder+'"'),'-LauncherId',"$LauncherId",'-Sentinel')
    $meta.arguments=$profileArgs
    $meta.status='recording'
    $meta.start_utc=[DateTime]::UtcNow.ToString('o')
    $p=Start-Process -FilePath $Nsys -ArgumentList $profileArgs -RedirectStandardOutput (Join-Path $dir 'profile.stdout.txt') -RedirectStandardError (Join-Path $dir 'profile.stderr.txt') -PassThru -Wait
    $meta.exit_code=$p.ExitCode
    if (Test-Path -LiteralPath $cutoff) {$meta.cutoff=(Get-Content -LiteralPath $cutoff -Raw).Trim()}
    $meta.status=if ($p.ExitCode -ne 0) {'profiler_failed'} elseif ($meta.cutoff) {'cutoff'} elseif (!(Test-Path -LiteralPath $ready)) {'not_started'} else {'finished'}
    $meta.end_utc=[DateTime]::UtcNow.ToString('o')
    # Publish collection status before optional post-processing.
    $meta | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $dir 'collector.json') -Encoding UTF8
    $report=Join-Path $dir 'OASIS.nsys-rep'
    if ($p.ExitCode -eq 0 -and (Test-Path -LiteralPath $report -PathType Leaf)) {
        # Survey reads the existing report directly; never export SQLite.
        $s=Start-Process -FilePath $Nsys -ArgumentList @('survey',('--format=text'),('"'+$report+'"')) -RedirectStandardOutput (Join-Path $dir 'survey.stdout.txt') -RedirectStandardError (Join-Path $dir 'survey.stderr.txt') -PassThru
        if ($s.WaitForExit(60000)) {$meta.survey_exit_code=$s.ExitCode}
        else {
            # Only this optional survey subprocess, never the collector or OASIS.
            try {$s.Kill()} catch {}
            $meta.survey_exit_code='timeout'
        }
        # Export only the two documented hardware metric tables, after exit.
        # Never export ETW, stacks or the complete report.
        if ($CaptureProfile -eq 'nsight-metrics') {
        try {
            $eh=Start-Process -FilePath $Nsys -ArgumentList @('export','--help') -RedirectStandardOutput (Join-Path $dir 'export-help.stdout.txt') -RedirectStandardError (Join-Path $dir 'export-help.stderr.txt') -PassThru -Wait
            $exportHelp=(Get-Content -LiteralPath (Join-Path $dir 'export-help.stdout.txt') -Raw)+' '+(Get-Content -LiteralPath (Join-Path $dir 'export-help.stderr.txt') -Raw)
            if ($eh.ExitCode -ne 0 -or $exportHelp -notmatch '(?<![\w-])--tables(?![\w-])') {throw 'Selective SQLite export not supported; no full export attempted'}
            $db=Join-Path $dir 'gpu-metrics.sqlite'
            $e=Start-Process -FilePath $Nsys -ArgumentList @('export','--type=sqlite','--tables=^GPU_METRICS$,^TARGET_INFO_GPU_METRICS$','--output',('"'+$db+'"'),('"'+$report+'"')) -RedirectStandardOutput (Join-Path $dir 'export.stdout.txt') -RedirectStandardError (Join-Path $dir 'export.stderr.txt') -PassThru -Wait
            $meta['metric_export_exit_code']=$e.ExitCode
            if ($e.ExitCode -eq 0 -and (Test-Path -LiteralPath $db -PathType Leaf)) {
                $meta['metric_sqlite']='nsight/gpu-metrics.sqlite'
            }
        } catch {$meta['metric_export_error']=$_.Exception.Message}
        }
    }
} catch {$meta.error=$_.Exception.Message;$meta.status='failed'}
finally {
    if (!$meta.end_utc) {$meta.end_utc=[DateTime]::UtcNow.ToString('o')}
    $meta | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $dir 'collector.json') -Encoding UTF8
}
