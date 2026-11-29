# External, opt-in RTX observation. No engine injection or driver settings.
function Get-RtxUtc { [DateTime]::UtcNow.ToString('o') }

function Start-RtxNvml([string]$Dir) {
    $m=[ordered]@{status='unavailable';process=$null;device=$null;fields=@();start_utc=$null;error=$null}
    try {
        $smi=Get-Command nvidia-smi.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
        if (!$smi) {throw 'nvidia-smi.exe absent'}
        $devices=@(& $smi.Source '--query-gpu=uuid,pci.bus_id,name,driver_version' '--format=csv,noheader,nounits')
        if ($LASTEXITCODE -ne 0) {throw 'GPU discovery failed'}
        $list=@($devices | ConvertFrom-Csv -Header uuid,pci,name,driver | ForEach-Object {
            [pscustomobject]@{uuid=$_.uuid.Trim();pci=$_.pci.Trim();name=$_.name.Trim();driver=$_.driver.Trim()}
        })
        $list | ConvertTo-Json -Depth 3 | Set-Content -LiteralPath (Join-Path $Dir 'devices.json') -Encoding UTF8
        if ($env:OASIS_RTX_GPU_UUID) {$chosen=@($list | Where-Object {$_.uuid -eq $env:OASIS_RTX_GPU_UUID})}
        elseif ($list.Count -eq 1) {$chosen=$list}
        else {$chosen=@($list | Where-Object {$_.name -match 'RTX 5060 Ti'})}
        if ($chosen.Count -ne 1) {throw 'Ambiguous GPU: set OASIS_RTX_GPU_UUID to a discovered UUID'}
        $m.device=$chosen[0]
        $fields=@('timestamp','uuid','pci.bus_id','name','driver_version','pstate','utilization.gpu','utilization.memory','memory.total','memory.used','memory.free','temperature.gpu','power.draw','clocks.current.graphics','clocks.current.sm','clocks.current.memory')
        $help=@(& $smi.Source '--help-query-gpu') -join "`n"
        foreach ($field in @('pcie.link.gen.current','pcie.link.width.current','clocks_event_reasons.active')) {
            if ($help -match ('"'+[regex]::Escape($field)+'"')) {$fields+=$field}
        }
        $m.fields=$fields
        $m.start_utc=Get-RtxUtc
        $m.process=Start-Process -FilePath $smi.Source -ArgumentList @(('--id='+$m.device.uuid),('--query-gpu='+($fields -join ',')),'--format=csv,noheader,nounits','--loop=1') -RedirectStandardOutput (Join-Path $Dir 'nvml.csv') -RedirectStandardError (Join-Path $Dir 'nvml.stderr.txt') -WindowStyle Hidden -PassThru
        $m['pid']=$m.process.Id
        try {$m.process.PriorityClass=[Diagnostics.ProcessPriorityClass]::BelowNormal} catch {}
        $m.status='started'
    } catch {$m.error=$_.Exception.Message}
    return $m
}

function Stop-RtxNvml($Collector,[string]$Dir,[string]$Folder,$App) {
    $p=$Collector.process
    $null=$Collector.Remove('process')
    $Collector['stop_utc']=Get-RtxUtc
    if ($p) {
        try {
            $p.Refresh()
            $Collector['cpu_seconds']=$p.TotalProcessorTime.TotalSeconds
            $Collector['exited_before_stop']=$p.HasExited
            if (!$p.HasExited) {$p.Kill();$null=$p.WaitForExit(3000)}
            if ($p.HasExited) {$Collector['exit_code']=$p.ExitCode}
        } catch {$Collector['stop_error']=$_.Exception.Message}
    }
    $raw=Join-Path $Dir 'nvml.csv'
    $Collector['samples']=0
    $stderr=Join-Path $Dir 'nvml.stderr.txt'
    if (Test-Path -LiteralPath $stderr) {$Collector['stderr_tail']=@(Get-Content -LiteralPath $stderr -Tail 12)}
    $Collector['coverage_complete']=$false
    if (Test-Path -LiteralPath $raw -PathType Leaf) {
        $rows=@(Get-Content -LiteralPath $raw | Where-Object {$_ -match '^\d{4}/\d{2}/\d{2} \d{2}:\d{2}:\d{2}'})
        $valid=@()
        $stamps=@()
        foreach ($line in $rows) {
            $columns=$line -split ','
            if ($columns.Count -ne $Collector.fields.Count -or $columns[1].Trim() -ne $Collector.device.uuid) {continue}
            $t=[datetime]::MinValue
            if (![datetime]::TryParseExact($columns[0].Trim(),[string[]]@('yyyy/MM/dd HH:mm:ss.fff','yyyy/MM/dd HH:mm:ss'),[Globalization.CultureInfo]::InvariantCulture,[Globalization.DateTimeStyles]::AssumeLocal,[ref]$t)) {continue}
            $valid+=$line;$stamps+=$t.ToUniversalTime()
        }
        $Collector.samples=$valid.Count
        if ($valid.Count) {
            $Collector['first_sample_utc']=$stamps[0].ToString('o')
            $Collector['last_sample_utc']=$stamps[-1].ToString('o')
            $gaps=@(for ($i=1;$i -lt $stamps.Count;$i++) {($stamps[$i]-$stamps[$i-1]).TotalSeconds})
            if ($gaps.Count) {
                $g=$gaps | Measure-Object -Minimum -Maximum -Average
                $Collector['interval_s_min']=$g.Minimum;$Collector['interval_s_max']=$g.Maximum;$Collector['interval_s_mean']=$g.Average
            }
            if ($App.application_start_utc -and $App.application_end_utc) {
                $start=[datetime]::Parse($App.application_start_utc).ToUniversalTime()
                $end=[datetime]::Parse($App.application_end_utc).ToUniversalTime()
                $Collector.coverage_complete=($stamps[0] -le $start.AddSeconds(2) -and $stamps[-1] -ge $end.AddSeconds(-2) -and $valid.Count -ge 2 -and $Collector.interval_s_max -le 3 -and $Collector.interval_s_min -gt 0)
            }
            $Collector.status=if ($Collector.coverage_complete) {'captured'} else {'partial_samples'}
            (@('NVML GPU-wide; timestamps local in raw CSV; N/A is not zero; nominal 1 Hz',($Collector.fields -join ','))+$valid) | Set-Content -LiteralPath (Join-Path $Folder 'rtx-telemetry.log') -Encoding UTF8
        } else {$Collector.status='no_samples'}
    }
    return $Collector
}

function Get-RtxDumpCandidates([string[]]$Roots) {
    foreach ($root in $Roots) {
        if ($root -and (Test-Path -LiteralPath $root -PathType Container)) {
            Get-ChildItem -LiteralPath $root -File -Recurse -ErrorAction SilentlyContinue | Where-Object {$_.Extension -in @('.nv-gpudmp','.nvdbg')}
        }
    }
}
function Get-RtxAftermath([string]$Dir) {
    $roots=@(@($env:OASIS_AFTERMATH_DIR,$env:OASIS_AFTERMATH_DEBUG_DIR) | Where-Object {$_} | ForEach-Object {[IO.Path]::GetFullPath($_).TrimEnd('\')} | Select-Object -Unique)
    $monitor=@(Get-Process -Name 'nv-aftermath-monitor' -ErrorAction SilentlyContinue)
    $before=@{}
    foreach ($f in (Get-RtxDumpCandidates $roots)) {$before[$f.FullName]="$($f.Length):$($f.LastWriteTimeUtc.Ticks)"}
    [ordered]@{status='external_setup_required';roots=$roots;monitor_pids=@($monitor | ForEach-Object {$_.Id});before=$before;error=$null;whitelist_verified=$false}
}
function Get-RtxNewDumps($A) {
    @(Get-RtxDumpCandidates $A.roots | Where-Object {
        !$A.before.ContainsKey($_.FullName) -or $A.before[$_.FullName] -ne "$($_.Length):$($_.LastWriteTimeUtc.Ticks)"
    } | Sort-Object FullName -Unique)
}
function Copy-RtxStableDump($File,[string]$Destination) {
    # Reject concurrent writers. Keep original names for NVIDIA shader lookup.
    $source=$null;$target=$null
    try {
        $source=[IO.File]::Open($File.FullName,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::Read)
        if ($source.Length -le 0) {throw 'empty dump'}
        $target=[IO.File]::Open($Destination,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::None)
        $source.CopyTo($target)
        $target.Dispose();$target=$null
        $source.Dispose();$source=$null
        return $true
    } catch {
        if ($target) {$target.Dispose();$target=$null;Remove-Item -LiteralPath $Destination -Force -ErrorAction SilentlyContinue}
        return $false
    } finally {
        if ($source) {$source.Dispose()}
        if ($target) {$target.Dispose()}
    }
}
function Save-RtxAftermath($A,[string]$Dir,$App,[bool]$Selected) {
    $artifacts=@();$copied=@{}
    $watch=[Diagnostics.Stopwatch]::StartNew()
    if ($A.roots.Count) {
        $dest=Join-Path $Dir 'aftermath'
        New-Item -ItemType Directory -Path $dest -Force | Out-Null
        $crashed=$Selected -and $null -ne $App.application_exit_code -and $App.application_exit_code -ne 0
        $lastChange=0.0
        do {
            $pending=0
            foreach ($f in (Get-RtxNewDumps $A)) {
                if ($copied.ContainsKey($f.FullName)) {continue}
                $pending++
                $rootIndex=-1
                for ($i=0;$i -lt $A.roots.Count;$i++) {
                    if ($f.FullName.StartsWith($A.roots[$i]+'\',[StringComparison]::OrdinalIgnoreCase)) {$rootIndex=$i;break}
                }
                if ($rootIndex -lt 0) {continue}
                $relative=$f.FullName.Substring($A.roots[$rootIndex].Length+1)
                $name=Join-Path ('root-'+$rootIndex) $relative
                $copy=Join-Path $dest $name
                try {
                    New-Item -ItemType Directory -Path (Split-Path -Parent $copy) -Force | Out-Null
                    if (!(Copy-RtxStableDump $f $copy)) {continue}
                    $artifacts+=@([ordered]@{file=$name;bytes=(Get-Item -LiteralPath $copy).Length;sha256=(Get-FileHash -LiteralPath $copy -Algorithm SHA256).Hash;source_utc=$f.LastWriteTimeUtc.ToString('o');attribution='dedicated folder; verify dump PID in inspector'})
                    $copied[$f.FullName]=$true
                    $pending--
                    $lastChange=$watch.Elapsed.TotalSeconds
                } catch {$A.error=$_.Exception.Message}
            }
            $dumpCount=@($artifacts | Where-Object {$_.file -like '*.nv-gpudmp'}).Count
            # Post-exit collection only. No timeout imposed on the application.
            if (!$crashed -or ($dumpCount -gt 0 -and $pending -eq 0 -and ($watch.Elapsed.TotalSeconds-$lastChange) -ge 3) -or $watch.Elapsed.TotalSeconds -ge 30) {break}
            Start-Sleep -Seconds 1
        } while ($true)
        $A['artifacts']=$artifacts
        $A['dump_count']=$dumpCount
        $A['pending_files']=$pending
        $A['post_exit_collection_seconds']=[Math]::Round($watch.Elapsed.TotalSeconds,3)
        $A.status=if ($dumpCount -gt 0) {'dump_available'} elseif ($A.monitor_pids.Count) {'monitor_seen_no_dump'} else {'monitor_not_verified'}
        if ($crashed -and !$dumpCount) {Write-Host 'Aftermath: aucun dump collecte; verifier whitelist et dossiers. Un dump tardif peut rester dans le dossier source.'}
        if ($dumpCount -gt 0) {Write-Host "Aftermath: $dumpCount dump(s) local(aux) dans $dest"}
    }
    $null=$A.Remove('before')
    return $A
}

function Invoke-RtxDirect([string]$Exe,[string]$Bin,[string]$Folder,[string]$Profile) {
    $dir=Join-Path $Folder 'rtx'
    New-Item -ItemType Directory -Path $dir -Force | Out-Null
    $m=[ordered]@{profile=$Profile;status='unavailable';started_utc=(Get-RtxUtc);application_exit_code=$null;application_start_utc=$null;application_end_utc=$null;application_seconds=$null;application_pid=$null;error=$null}
    $nv=$null;$af=$null
    try {
        if ($Profile -in @('nvml','timeline')) {$nv=Start-RtxNvml $dir}
        if ($Profile -eq 'aftermath') {
            $af=Get-RtxAftermath $dir
            if (!$af.roots.Count) {Write-Host 'Aftermath non configure: voir PLAN_RTX.md. OASIS sera lance normalement.'}
        }
    } catch {$m.error=$_.Exception.Message}
    try {
        if ($nv -and $nv.status -eq 'unavailable') {Write-Host "NVML indisponible: $($nv.error). OASIS sera lance normalement."}
        $m.application_start_utc=Get-RtxUtc
        $clock=[Diagnostics.Stopwatch]::StartNew()
        $p=Start-Process -FilePath $Exe -WorkingDirectory $Bin -ArgumentList @('--interactive','--diagnostic',('"'+$Folder+'"')) -PassThru
        $m.application_pid=$p.Id
        $next=10
        while (!$p.WaitForExit(1000)) {
            if ($clock.Elapsed.TotalSeconds -ge $next) {
                $elapsed=[int]$clock.Elapsed.TotalSeconds
                Write-Host "OASIS $elapsed s | RTX $Profile"
                $next=$elapsed+10
            }
        }
        $clock.Stop();$p.Refresh()
        $m.application_seconds=[Math]::Round($clock.Elapsed.TotalSeconds,3)
        $m.application_exit_code=$p.ExitCode
    } catch {$m['application_error']=$_.Exception.Message}
    finally {
        $m.application_end_utc=Get-RtxUtc
        if ($nv) {
            try {$m['nvml']=Stop-RtxNvml $nv $dir $Folder $m;$m.status=$m.nvml.status}
            catch {$m['collector_error']=$_.Exception.Message}
        }
        if ($af) {
            try {$m['aftermath']=Save-RtxAftermath $af $dir $m ($Profile -eq 'aftermath');if ($Profile -eq 'aftermath') {$m.status=$m.aftermath.status}}
            catch {$m['aftermath_error']=$_.Exception.Message}
        }
    }
    $m['ended_utc']=Get-RtxUtc
    $m['coverage_complete']=($m.nvml -and $m.nvml.coverage_complete)
    return $m
}

function Write-RtxSummary([string]$Folder,[string]$Bin,$Meta,$Profile) {
    $dir=Join-Path $Folder 'rtx'
    New-Item -ItemType Directory -Path $dir -Force | Out-Null
    $lines=@('OASIS RTX investigation',('session='+[IO.Path]::GetFileName($Folder)),('revision='+$Meta.revision),('exe_sha256='+$Meta.exe_sha256),('mode='+$Meta.mode),('profile='+$Meta.rtx_profile))
    $log=Join-Path $Folder 'OASIS.log'
    $lodSegments=0;$lodExpectedSegments=20;$lodComplete=$false;$crashEvidence=$false
    if (Test-Path -LiteralPath $log -PathType Leaf) {
        $entries=@(Get-Content -LiteralPath $log)
        $lodComplete=[bool]($entries -match '^lod_result=complete\s*$')
        foreach ($entry in ($entries -match '^lod_version=[2-5] ' | Select-Object -First 1)) {
            if ($entry -match '\bblocks=(\d+)\s+segments=(\d+)\b') {
                $lodExpectedSegments=[int]$Matches[1]*[int]$Matches[2]
            }
        }
        $lodSegments=@($entries -match '^lod_segment_end block=\d+ segment=\d+ submitted=[1-9]\d*').Count
        $lines+=@(('lod_complete='+$lodComplete),('lod_segments='+$lodSegments))
        $submitted=@($entries -match '^xr_startup_end.*submitted=1')
        $lines+=@('startup_submitted_logged='+$submitted.Count)
        if ($submitted.Count) {$lines+=@(('first_submit='+$submitted[0]),('last_submit='+$submitted[-1]))}
        $errors=@($entries -match '^(erreur|dred_|blocage_ms|reprise=|lod_result=|resultat=|rtx_stop_request |rtx_timeline=)')
        $crashEvidence=[bool]($errors -match '^erreur=|^dred_begin')
        $lines+=@('--- engine error / DRED / stall ---')+$errors
        $lines+=@('--- startup / publication (first 20, last 40) ---')
        $events=@($entries -match '^(gpu_startup phase=|mg2_a17 valid=|lod23_territorial_publish|lod23_select_stage end=|mg2_a18_queue|lod_block=)')
        $lines+=@($events | Select-Object -First 20)+@($events | Select-Object -Last 40)
    } else {$lines+='engine log absent'}
    $Meta['engine_complete']=($Meta.exit_code -eq 0 -and (Test-Path -LiteralPath $log -PathType Leaf) -and ($Meta.mode -ne 'lod' -or ($lodComplete -and $lodSegments -eq $lodExpectedSegments)))
    $Meta['lod_segments']=$lodSegments
    $Meta['crash_evidence']=$crashEvidence
    try {
        $from=[datetime]::Parse($Profile.started_utc).ToLocalTime()
        $to=[datetime]::Parse($Profile.ended_utc).ToLocalTime().AddSeconds(1)
        foreach ($channel in @('Application','System')) {
            try {
                $filter=@{LogName=$channel;StartTime=$from;EndTime=$to}
                if ($channel -eq 'Application') {$filter.Id=@(1000,1001,1002)}
                else {$filter.ProviderName=@('Display','nvlddmkm','Microsoft-Windows-WER-SystemErrorReporting','Microsoft-Windows-DxgKrnl')}
                $events=@(Get-WinEvent -FilterHashtable $filter -ErrorAction Stop | Where-Object {$channel -eq 'System' -or $_.Message -match '(?i)OASIS\.exe|RuntimeIPCServiceClient_64\.dll|OVRServer|nsys\.exe'} | Select-Object -First 20)
                foreach ($event in $events) {
                    $lines+=@(('--- Windows '+$channel+' (system-wide unless PID matched) ---'),('id='+$event.Id+' provider='+$event.ProviderName+' utc='+$event.TimeCreated.ToUniversalTime().ToString('o')),$event.Message)
                    # A missing formatted driver message must not discard EventData.
                    try {
                        $raw=$event.ToXml()
                        $eventFile=Join-Path $dir ('event-'+$channel+'-'+$event.RecordId+'.xml')
                        [IO.File]::WriteAllText($eventFile,$raw,[Text.UTF8Encoding]::new($false))
                        $xml=[xml]$raw
                        $data=@(foreach ($node in @($xml.Event.EventData.Data)) {
                            if ($node -is [System.Xml.XmlElement]) {[ordered]@{name=$node.GetAttribute('Name');value=$node.InnerText}}
                            elseif ($null -ne $node) {[ordered]@{name='';value=[string]$node}}
                        })
                        $lines+=('event_record_id='+$event.RecordId)
                        $lines+=('event_data='+(ConvertTo-Json -InputObject $data -Compress -Depth 4))
                        if ($xml.Event.EventData.Binary) {$lines+=('event_binary='+[string]$xml.Event.EventData.Binary)}
                        if ($channel -eq 'Application') {
                            $appName=@($data | Where-Object {$_.name -eq 'AppName'} | Select-Object -First 1)
                            $appPid=@($data | Where-Object {$_.name -eq 'ProcessId'} | Select-Object -First 1)
                            if ($appName.Count -and $appName[0].value -ieq 'OASIS.exe' -and $appPid.Count) {
                                $parsedPid=0L
                                $pidText=[string]$appPid[0].value
                                if ($pidText -match '^0x[0-9a-fA-F]+$') {$parsedPid=[Convert]::ToInt64($pidText.Substring(2),16)}
                                elseif ($pidText -match '^\d+$') {$parsedPid=[long]$pidText}
                                $matched=($parsedPid -gt 0 -and $parsedPid -eq $Profile.application_pid)
                                $lines+=('event_oasis_pid_match='+$matched)
                                if ($matched) {
                                    $module=@($data | Where-Object {$_.name -eq 'ModuleName'} | Select-Object -First 1)
                                    $version=@($data | Where-Object {$_.name -eq 'ModuleVersion'} | Select-Object -First 1)
                                    if ($module.Count -and $module[0].value -ieq 'RuntimeIPCServiceClient_64.dll' -and $version.Count) {$Meta['meta_ipc_version']=$version[0].value}
                                }
                            }
                        }
                    } catch {$lines+=('event_xml_error='+$_.Exception.Message)}
                    if ($channel -eq 'Application' -and $event.Message -match '(?i)OASIS\.exe') {$Meta.crash_evidence=$true}
                }
            } catch {$lines+=('event_query_'+$channel+'='+$_.Exception.Message)}
        }
    } catch {$lines+=('event_window_error='+$_.Exception.Message)}
    # Shader binary provenance after run, not on the rendering thread.
    try {
        $files=@(Get-ChildItem -LiteralPath $Bin -File -Recurse -ErrorAction SilentlyContinue | Where-Object {$_.Extension -in @('.cso','.dxil','.spv','.dxbc')})
        $manifest=@(foreach ($f in ($files | Sort-Object FullName)) { (Get-FileHash -LiteralPath $f.FullName -Algorithm SHA256).Hash+' '+$f.FullName.Substring($Bin.Length+1) })
        $manifest | Set-Content -LiteralPath (Join-Path $dir 'shader-binaries.sha256') -Encoding UTF8
        $Meta['shader_binary_count']=$files.Count
        if ($files.Count) {$Meta['shader_manifest_sha256']=(Get-FileHash -LiteralPath (Join-Path $dir 'shader-binaries.sha256') -Algorithm SHA256).Hash}
        $lines+=@(('shader_binary_count='+$files.Count),('shader_manifest_sha256='+$Meta.shader_manifest_sha256))
    } catch {$lines+=('shader_manifest_error='+$_.Exception.Message)}
    try {
        if ($Meta.revision -match '^[0-9a-f]{40}$') {
            $tree=@(& git rev-parse ($Meta.revision+':shaders') 2>$null)
            if ($LASTEXITCODE -eq 0 -and $tree.Count -eq 1) {$Meta['shader_source_tree']=$tree[0]}
        }
        if (!$Meta.meta_ipc_version) {
            $parents=@($env:ProgramW6432,$env:ProgramFiles,[Environment]::GetEnvironmentVariable('ProgramFiles(x86)')) | Where-Object {$_} | Select-Object -Unique
            foreach ($parent in $parents) {
                $metaDll=Join-Path $parent 'Oculus\Support\oculus-runtime\RuntimeIPCServiceClient_64.dll'
                if (Test-Path -LiteralPath $metaDll -PathType Leaf) {$Meta['meta_ipc_version']=(Get-Item -LiteralPath $metaDll).VersionInfo.FileVersion;break}
            }
        }
        $lines+=@(('shader_source_tree='+$Meta.shader_source_tree),('meta_ipc_version='+$Meta.meta_ipc_version))
    } catch {$lines+=('provenance_error='+$_.Exception.Message)}
    if ($Profile.aftermath -and $Profile.aftermath.status -eq 'dump_available') {$Meta.crash_evidence=$true}
    if ($Meta.rtx_profile -eq 'timeline') {
        $traceLog=Join-Path $dir 'timeline.log'
        $Meta['timeline_status']='unavailable'
        if (Test-Path -LiteralPath $traceLog -PathType Leaf) {
            $python=Get-Command python.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
            $py=Get-Command py.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
            $script=Join-Path $PSScriptRoot 'RtxTimeline.py'
            $old=$ErrorActionPreference
            try {
                $ErrorActionPreference='Continue'
                if ($py) {$output=@(& $py.Source -3 $script $traceLog 2>&1)}
                elseif ($python) {$output=@(& $python.Source $script $traceLog 2>&1)}
                else {throw 'Python 3 unavailable; raw timeline kept locally'}
                $exitCode=$LASTEXITCODE
                $output | ForEach-Object {$_.ToString()} | Set-Content -LiteralPath (Join-Path $Folder 'rtx-timeline-summary.log') -Encoding UTF8
                $Meta.timeline_status=if ($exitCode -eq 0) {'exported'} else {'partial_or_failed'}
            } catch {$Meta['timeline_error']=$_.Exception.Message}
            finally {$ErrorActionPreference=$old}
        }
        $lines+=('timeline_status='+$Meta.timeline_status)
    }
    $lines+=@(('engine_complete='+$Meta.engine_complete),('crash_evidence='+$Meta.crash_evidence),'--- collector metadata ---',($Profile | ConvertTo-Json -Depth 8))
    $lines | Set-Content -LiteralPath (Join-Path $Folder 'rtx-summary.log') -Encoding UTF8
}
