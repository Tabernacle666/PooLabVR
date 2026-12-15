param([switch]$Build, [string]$Mode = 'beta', [switch]$Nsight, [switch]$Auto, [switch]$VerboseRtx,[switch]$Night,[switch]$Sun,[switch]$Mg2Review)
$ErrorActionPreference = 'Stop'
if ([string]::IsNullOrWhiteSpace($Mode)) { $Mode = 'beta' }
$Mode = $Mode.ToLowerInvariant()
if ($Mg2Review -and ($Mode -ne 'beta' -or !$Sun -or $Night)) {throw 'MG2 review requires beta sun mg2'}
if ($Mode -notin @('cosmos','foret','bureau','hall','loop','walk','sun','prism','lod','bench','benchroof','terr','coolprit','chokepoint','target','beta')) {
    Write-Host 'Usage: pull_compile_run.bat ou run.bat cosmos|foret|bureau|loop|walk|sun|prism|lod|bench|benchroof|terr|coolprit|chokepoint|target|beta'
    exit 2
}
$repo = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $repo
function Invoke-Checked([string]$Program, [string[]]$Arguments) {
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Program a echoue ($LASTEXITCODE)" }
}
$cacheLease = $null
$cacheStarted = $null
$managedCache = $false
try {
    $branch = (& git branch --show-current).Trim()
    if ($LASTEXITCODE -ne 0 -or $branch -notmatch '^(main|integration|team/[a-z0-9-]+)$') { throw 'Branche OASIS active requise.' }
    if ($Build) {
        $env:GIT_TERMINAL_PROMPT = '0'
        $env:GCM_INTERACTIVE = 'Never'
        if ($branch -eq 'team/moteur') {
            # The creator's MOTEUR checkout is a reception copy. The published
            # branch is authoritative, including after a corrected history.
            Invoke-Checked git @('fetch','--no-tags','origin',"refs/heads/$branch")
            $target = (& git rev-parse --verify FETCH_HEAD).Trim()
            if ($LASTEXITCODE -ne 0 -or $target -notmatch '^[0-9a-f]{40}
        Invoke-Checked powershell.exe @('-NoProfile','-ExecutionPolicy','Bypass','-File', (Join-Path $PSScriptRoot 'Build.ps1'),'-Target','all')
    }
    if ($Nsight) {$VerboseRtx=$true}
    if ($Mode -eq 'beta' -and $VerboseRtx) {throw 'BETA est une session libre sans profilage.'}
    $rtxProfile=$null
    if ($VerboseRtx) {
        if ($Mode -eq 'target') {throw 'verbose exige une session avec journal, par exemple cosmos ou lod'}
        $rtxProfile=if ($env:OASIS_RTX_PROFILE) {$env:OASIS_RTX_PROFILE.ToLowerInvariant()} elseif ($Nsight) {'nsight-metrics'} elseif ($Mode -in @('lod','prism')) {'timeline'} else {'nvml'}
        if ($rtxProfile -notin @('nvml','timeline','aftermath','nsight-wddm','nsight-metrics')) {throw "Unknown RTX profile: $rtxProfile"}
        if ($rtxProfile -eq 'timeline' -and $Mode -notin @('lod','prism')) {throw 'timeline exige lod ou prism'}
        . (Join-Path $PSScriptRoot 'RtxSession.ps1')
        $Nsight=$rtxProfile -like 'nsight-*'
        if ($Nsight) {
            . (Join-Path $PSScriptRoot 'NsightSession.ps1')
            try {$nsys=Find-OasisNsys} catch {$nsys=$null;$nsightUnavailable=$_.Exception.Message;Write-Host "Nsight indisponible: $nsightUnavailable"}
        }
    }
    $bin = Join-Path $repo 'build\bin\Release'
    $exe = Join-Path $bin 'OASIS.exe'
    if (!(Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'OASIS.exe absent. Utiliser pull_compile_run.bat.' }
    $sourcePack = Join-Path $repo 'assets\packs\oasis_mg2_v1'
    if (!$Build -and (Test-Path (Join-Path $sourcePack 'pack.json'))) {
        Invoke-Checked cmake @("-DSOURCE_ROOT=$sourcePack", "-DTARGET_ROOT=$bin\packs\oasis_mg2_v1", '-P', (Join-Path $PSScriptRoot 'stage_oasis_mg2.cmake'))
    }
    $dress = Join-Path $repo 'assets\packs\oasis_dressing_v1'
    if (!$Build -and (Test-Path (Join-Path $dress 'wear_rules.json'))) {
        Invoke-Checked cmake @('-E','copy_directory_if_different',$dress,"$bin\packs\oasis_dressing_v1")
    }
    $checkoutRevision = (& git rev-parse HEAD).Trim()
    $buildIdentity = Join-Path $bin 'OASIS.session-revision.json'
    $exeHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $exe).Hash
    if ($Build) {
        @{revision=$checkoutRevision;sha256=$exeHash} | ConvertTo-Json | Set-Content -LiteralPath $buildIdentity -Encoding UTF8
    }
    $env:OASIS_SOURCE_REVISION = 'unknown'
    if (Test-Path -LiteralPath $buildIdentity) {
        $identity = Get-Content -LiteralPath $buildIdentity -Raw | ConvertFrom-Json
        if ($identity.sha256 -eq $exeHash) { $env:OASIS_SOURCE_REVISION = $identity.revision }
    }
    # Keep the actual build revision, even after committing diagnostics.
    # Fail closed: all differences require a build except an explicit list of
    # session-only files that cannot participate in compilation or asset staging.
    $buildCompatible = $env:OASIS_SOURCE_REVISION -eq $checkoutRevision
    $buildCompatibility = if ($buildCompatible) { 'exact_revision' } else { 'unverified' }
    if (!$buildCompatible -and $env:OASIS_SOURCE_REVISION -match '^[0-9a-fA-F]{40}$') {
        & git merge-base --is-ancestor $env:OASIS_SOURCE_REVISION $checkoutRevision
        if ($LASTEXITCODE -eq 0) {
            $paths = @('.', ':(exclude)diagnostics/sessions/**',
                ':(exclude)PLAN_RTX.md',
                ':(exclude)run.bat', ':(exclude)pull_compile_run.bat', ':(exclude)nsight.bat',
                ':(exclude)tools/LaunchSession.ps1', ':(exclude)tools/RunSession.ps1',
                ':(exclude)tools/StageVehicle.ps1', ':(exclude)tools/MaterializeRuntimePackage.py',
                ':(exclude)tools/RtxSession.ps1', ':(exclude)tools/NsightSession.ps1',
                ':(exclude)tools/NsightPassive.ps1', ':(exclude)tools/NsightOneClick.ps1',
                ':(exclude)tools/NsightGpuMetrics.py', ':(exclude)tools/RtxTimeline.py',
                ':(exclude)aftermath.bat', ':(exclude)tools/AftermathSetup.ps1')
            & git diff --quiet --no-ext-diff --no-renames $env:OASIS_SOURCE_REVISION $checkoutRevision -- @paths
            if ($LASTEXITCODE -eq 0) {
                $buildCompatible = $true
                $buildCompatibility = 'session_only_changes'
                Write-Host 'Executable identique : seuls les diagnostics ou lanceurs ont change. Aucune recompilation.'
            }
        }
    }
    if (!$buildCompatible) {
        if ($Mode -eq 'beta') {throw 'OASIS exige un executable compatible. Utiliser pull_compile_run.bat.'}
        if ($Mode -in @('loop','walk','prism','lod','bench','benchroof','terr','coolprit','chokepoint')) { throw "Diagnostic $Mode refuse : executable non identifie ou entrees de compilation differentes. Utiliser pull_compile_run.bat $Mode." }
        Write-Host 'Attention : executable non identifie ou entrees de compilation differentes. Compilation volontairement ignoree.'
    }
    $env:OASIS_SOURCE_DIRTY = '0'
    & git diff --quiet
    if ($LASTEXITCODE -ne 0) { $env:OASIS_SOURCE_DIRTY = '1' }
    & git diff --cached --quiet
    if ($LASTEXITCODE -ne 0) { $env:OASIS_SOURCE_DIRTY = '1' }
    if ($Mode -in @('loop','walk','prism','lod','bench','benchroof','terr','coolprit','chokepoint') -and $env:OASIS_SOURCE_DIRTY -ne '0') { throw 'Loop refuse : sources modifiees. Committer avant le diagnostic.' }
    $env:OASIS_BETA_NIGHT = if ($Night -and $Mode -eq 'beta') {'1'} else {'0'}
    $env:OASIS_BETA_SUN = if ($Sun -and !$Night -and $Mode -eq 'beta') {'1'} else {'0'}
    $env:OASIS_BETA_MG2_REVIEW = if ($Mg2Review) {'1'} else {'0'}
    $env:OASIS_SESSION_MODE = $Mode
    $env:OASIS_RTX_VERBOSE = if ($VerboseRtx) {'1'} else {'0'}
    $env:OASIS_RTX_TIMELINE = if ($rtxProfile -eq 'timeline') {'1'} else {'0'}
    . (Join-Path $PSScriptRoot 'CacheSession.ps1')
    $cache = Enter-OasisCache -Repo $repo
    $cacheLease = $cache.Lease
    $cacheStarted = $cache.Started
    $managedCache = $cache.Managed
    New-Item -ItemType Directory -Force -Path (Join-Path $repo '.oasis-local') | Out-Null
    if ($Mode -in @('target','beta')) {
        # Free play: no diagnostic directory, automatic capture or session commit.
        if ($Mode -eq 'beta' -and !$Mg2Review) {
            # Only integrated runtime assets are staged; laboratory vehicles stay out.
            Remove-Item Env:OASIS_FABLES_ASSET, Env:OASIS_BIKE_GLB, Env:OASIS_ROCKSTAR_GLB -ErrorAction SilentlyContinue
            $bigred = & (Join-Path $PSScriptRoot 'StageVehicle.ps1') -Vehicle bigred
            $env:OASIS_BIGRED_GLB = $bigred.Model
            $lamp = & (Join-Path $PSScriptRoot 'StageVehicle.ps1') -Vehicle lamp
            $env:OASIS_LAMP_GLB = $lamp.Model
            # Local BASALT journal only; no automatic Git upload or full profiling.
            $env:OASIS_BASALT_LOG = Join-Path $repo '.oasis-local\basalt-latest.log'
            Set-Content -LiteralPath $env:OASIS_BASALT_LOG -Encoding UTF8 -Value "basalt_session revision=$($env:OASIS_SOURCE_REVISION) checkout=$checkoutRevision"
            Remove-Item Env:OASIS_ARCHITECTURAL_BENCH, Env:OASIS_EXPORT_ARCHITECTURE -ErrorAction SilentlyContinue
        }
        if ($Mg2Review) {
            Remove-Item Env:OASIS_FABLES_ASSET, Env:OASIS_BIGRED_GLB, Env:OASIS_BIKE_GLB, Env:OASIS_ROCKSTAR_GLB, Env:OASIS_LAMP_GLB, Env:OASIS_BASALT_LOG -ErrorAction SilentlyContinue
            $stamp = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
            $folder = Join-Path $repo "diagnostics\mg2-review\$stamp-$PID"
            New-Item -ItemType Directory -Force -Path (Join-Path $folder 'live') | Out-Null
            Write-Host "MG2 review : $folder"
            $process = Start-Process -FilePath $exe -WorkingDirectory $bin -ArgumentList @('--interactive','--diagnostic',('"' + $folder + '"')) -Wait -PassThru
            Write-Host "Fin MG2 ($($process.ExitCode)). Journal et captures : $folder"
            exit $process.ExitCode
        }
        $process = Start-Process -FilePath $exe -WorkingDirectory $bin -ArgumentList @('--interactive') -Wait -PassThru
        exit $process.ExitCode
    }
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
    $relative = "diagnostics/sessions/$stamp-$Mode-$PID"
    $folder = Join-Path $repo $relative
    New-Item -ItemType Directory -Path $folder | Out-Null
    if ($Mode -notin @('loop','walk','sun','prism','lod')) { New-Item -ItemType Directory -Path (Join-Path $folder 'live') | Out-Null }
    Write-Host "Session : $folder"
    $profile = $null
    if ($VerboseRtx) {
        if ($Nsight -and $nsys) {$profile=Invoke-OasisNsight -Nsys $nsys -Exe $exe -Bin $bin -Folder $folder -CaptureProfile $rtxProfile}
        else {
            $profile=Invoke-RtxDirect -Exe $exe -Bin $bin -Folder $folder -Profile $rtxProfile
            if ($Nsight) {$profile.error=$nsightUnavailable;$profile.status='unavailable';$Nsight=$false}
        }
        $code=if ($null -eq $profile.application_exit_code) {1} else {$profile.application_exit_code}
    } else {
        $process = Start-Process -FilePath $exe -WorkingDirectory $bin -ArgumentList @('--interactive','--diagnostic',('"' + $folder + '"')) -Wait -PassThru
        $code = $process.ExitCode
    }
    $metadata = [ordered]@{mode=$Mode;revision=$env:OASIS_SOURCE_REVISION;checkout_revision=$checkoutRevision;exe_sha256=$exeHash;build_compatibility=$buildCompatibility;dirty=$env:OASIS_SOURCE_DIRTY;exit_code=$code;date=(Get-Date).ToString('o')}
    if ($Nsight) {
        try {
        $metadata['exit_code'] = $profile.application_exit_code
        $metadata['nsight'] = $profile
        $summary = @('Nsight Systems capture', ('status=' + $profile.status), ('profiler_exit_code=' + $profile.profiler_exit_code), ('report=' + $profile.report), ('sqlite=' + $profile.sqlite), ('version=' + $profile.version), ('trace_sources=' + ($profile.trace_sources -join ',')), ('omitted_options=' + ($profile.omitted_options -join ',')), ('error=' + $profile.error))
        $summary+=@(('application_exit_code='+$profile.application_exit_code),('oasis_log_present='+$profile.oasis_log_present),('application_error='+$profile.application_error),('application_seconds='+$profile.application_seconds),('coverage_complete='+$profile.coverage_complete),('lod_complete='+$profile.lod_complete),('lod_segments='+$profile.lod_segments))
        foreach ($name in @('collector.json','profile.stderr.txt','profile.stdout.txt','survey.stderr.txt','devices.stdout.txt','devices.stderr.txt','metrics.stdout.txt','metrics.stderr.txt','export.stderr.txt')) {
            $file=Join-Path (Join-Path $folder 'nsight') $name
            if (Test-Path -LiteralPath $file) {$summary+=@('', $name);$summary+=@(Get-Content -LiteralPath $file -Tail 35)}
        }
        $survey=Join-Path (Join-Path $folder 'nsight') 'survey.stdout.txt'
        if (Test-Path -LiteralPath $survey -PathType Leaf) {
            # Compact textual survey; raw report stays local.
            $summary+=@('', 'survey.stdout.txt (first 250 lines)')
            $summary+=@(Get-Content -LiteralPath $survey -TotalCount 250)
        }
        # Application Error / WER events can identify the failing module independently of profiler.
        try {
            $since=[datetime]::Parse($profile.started_utc).ToLocalTime()
            $events=@(Get-WinEvent -FilterHashtable @{LogName='Application';Id=1000,1001;StartTime=$since} -ErrorAction SilentlyContinue | Where-Object {$_.Message -match '(?i)OASIS\.exe|nsys\.exe|Nsight'} | Select-Object -First 8)
            foreach ($event in $events) {$summary+=@('',('event_id='+$event.Id),('event_time='+$event.TimeCreated.ToString('o')),$event.Message)}
        } catch {}
        $summary | Set-Content -LiteralPath (Join-Path $folder 'nsight-summary.log') -Encoding UTF8
        } catch {$metadata['nsight_summary_error']=$_.Exception.Message}
    }
    if ($VerboseRtx) {
        $metadata['rtx_profile']=$rtxProfile
        $metadata['rtx']=$profile
        $metadata['exit_code']=$profile.application_exit_code
        try {Write-RtxSummary -Folder $folder -Bin $bin -Meta $metadata -Profile $profile}
        catch {$metadata['summary_error']=$_.Exception.Message}
    }
    $metadata | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath (Join-Path $folder 'session.json') -Encoding UTF8
    if ($VerboseRtx) { Write-Host "Fin OASIS ($code), capture $($profile.status). Journaux : $folder" } else { Write-Host "Fin OASIS ($code). Journaux et captures : $folder" }
    # Consolidate actual runtime material omissions in the post-compile ticket.
    # Diagnostics and provenance metadata remain local.
    try {
        $ticket = Join-Path $repo 'logs\OASIS-materials-post-compile.md'
        $runtimeLog = Join-Path $folder 'OASIS.log'
        if ((Test-Path -LiteralPath $ticket) -and (Test-Path -LiteralPath $runtimeLog)) {
            $content = [IO.File]::ReadAllText($ticket)
            if ($content.Contains("Revision : $env:OASIS_SOURCE_REVISION")) {
                $marker = "## Observations de session"
                $pos = $content.IndexOf($marker,[StringComparison]::Ordinal)
                if ($pos -ge 0) {$content=$content.Substring(0,$pos)}
                $issues = @(Get-Content -LiteralPath $runtimeLog | Where-Object {$_ -match '^(asset_unavailable|asset_texture_missing|material_unclassified|mg2_room_asset_failed|mg2_poster_atlas_failed|mg2_hero_preflight_failed)' } | Sort-Object -Unique)
                $lines = @($marker,"Session : $relative (exit $code)","")
                if($issues.Count){$lines+=@($issues | ForEach-Object {"- $_"})}else{$lines+="Aucune anomalie de ce type dans ce journal."}
                [IO.File]::WriteAllText($ticket,$content.TrimEnd()+"`r`n`r`n"+($lines -join "`r`n")+"`r`n",[Text.UTF8Encoding]::new($false))
                Write-Host "Billet materiaux consolide : $ticket"
            }
        }
    } catch {Write-Host "Billet materiaux : $($_.Exception.Message)"}
    Write-Host 'Diagnostics locaux uniquement. Aucun commit ou push automatique.'
    exit $code
} catch {
    Write-Host "[OASIS] $($_.Exception.Message)"
    exit 1
} finally {
    if ($null -ne $cacheLease) {
        $cacheLease.Dispose()
        if ($managedCache) {
            try { Invoke-OasisCacheMaintenance -Root $env:OASIS_BAKE_CACHE -SessionStart $cacheStarted }
            catch { Write-Warning "Cache maintenance: $($_.Exception.Message)" }
        }
    }
}
) {throw 'Revision distante MOTEUR introuvable.'}
            $local = (& git rev-parse --verify HEAD).Trim()
            if ($LASTEXITCODE -ne 0 -or $local -notmatch '^[0-9a-f]{40}
        Invoke-Checked powershell.exe @('-NoProfile','-ExecutionPolicy','Bypass','-File', (Join-Path $PSScriptRoot 'Build.ps1'),'-Target','all')
    }
    if ($Nsight) {$VerboseRtx=$true}
    if ($Mode -eq 'beta' -and $VerboseRtx) {throw 'BETA est une session libre sans profilage.'}
    $rtxProfile=$null
    if ($VerboseRtx) {
        if ($Mode -eq 'target') {throw 'verbose exige une session avec journal, par exemple cosmos ou lod'}
        $rtxProfile=if ($env:OASIS_RTX_PROFILE) {$env:OASIS_RTX_PROFILE.ToLowerInvariant()} elseif ($Nsight) {'nsight-metrics'} elseif ($Mode -in @('lod','prism')) {'timeline'} else {'nvml'}
        if ($rtxProfile -notin @('nvml','timeline','aftermath','nsight-wddm','nsight-metrics')) {throw "Unknown RTX profile: $rtxProfile"}
        if ($rtxProfile -eq 'timeline' -and $Mode -notin @('lod','prism')) {throw 'timeline exige lod ou prism'}
        . (Join-Path $PSScriptRoot 'RtxSession.ps1')
        $Nsight=$rtxProfile -like 'nsight-*'
        if ($Nsight) {
            . (Join-Path $PSScriptRoot 'NsightSession.ps1')
            try {$nsys=Find-OasisNsys} catch {$nsys=$null;$nsightUnavailable=$_.Exception.Message;Write-Host "Nsight indisponible: $nsightUnavailable"}
        }
    }
    $bin = Join-Path $repo 'build\bin\Release'
    $exe = Join-Path $bin 'OASIS.exe'
    if (!(Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'OASIS.exe absent. Utiliser pull_compile_run.bat.' }
    $sourcePack = Join-Path $repo 'assets\packs\oasis_mg2_v1'
    if (!$Build -and (Test-Path (Join-Path $sourcePack 'pack.json'))) {
        Invoke-Checked cmake @("-DSOURCE_ROOT=$sourcePack", "-DTARGET_ROOT=$bin\packs\oasis_mg2_v1", '-P', (Join-Path $PSScriptRoot 'stage_oasis_mg2.cmake'))
    }
    $dress = Join-Path $repo 'assets\packs\oasis_dressing_v1'
    if (!$Build -and (Test-Path (Join-Path $dress 'wear_rules.json'))) {
        Invoke-Checked cmake @('-E','copy_directory_if_different',$dress,"$bin\packs\oasis_dressing_v1")
    }
    $checkoutRevision = (& git rev-parse HEAD).Trim()
    $buildIdentity = Join-Path $bin 'OASIS.session-revision.json'
    $exeHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $exe).Hash
    if ($Build) {
        @{revision=$checkoutRevision;sha256=$exeHash} | ConvertTo-Json | Set-Content -LiteralPath $buildIdentity -Encoding UTF8
    }
    $env:OASIS_SOURCE_REVISION = 'unknown'
    if (Test-Path -LiteralPath $buildIdentity) {
        $identity = Get-Content -LiteralPath $buildIdentity -Raw | ConvertFrom-Json
        if ($identity.sha256 -eq $exeHash) { $env:OASIS_SOURCE_REVISION = $identity.revision }
    }
    # Keep the actual build revision, even after committing diagnostics.
    # Fail closed: all differences require a build except an explicit list of
    # session-only files that cannot participate in compilation or asset staging.
    $buildCompatible = $env:OASIS_SOURCE_REVISION -eq $checkoutRevision
    $buildCompatibility = if ($buildCompatible) { 'exact_revision' } else { 'unverified' }
    if (!$buildCompatible -and $env:OASIS_SOURCE_REVISION -match '^[0-9a-fA-F]{40}$') {
        & git merge-base --is-ancestor $env:OASIS_SOURCE_REVISION $checkoutRevision
        if ($LASTEXITCODE -eq 0) {
            $paths = @('.', ':(exclude)diagnostics/sessions/**',
                ':(exclude)PLAN_RTX.md',
                ':(exclude)run.bat', ':(exclude)pull_compile_run.bat', ':(exclude)nsight.bat',
                ':(exclude)tools/LaunchSession.ps1', ':(exclude)tools/RunSession.ps1',
                ':(exclude)tools/StageVehicle.ps1', ':(exclude)tools/MaterializeRuntimePackage.py',
                ':(exclude)tools/RtxSession.ps1', ':(exclude)tools/NsightSession.ps1',
                ':(exclude)tools/NsightPassive.ps1', ':(exclude)tools/NsightOneClick.ps1',
                ':(exclude)tools/NsightGpuMetrics.py', ':(exclude)tools/RtxTimeline.py',
                ':(exclude)aftermath.bat', ':(exclude)tools/AftermathSetup.ps1')
            & git diff --quiet --no-ext-diff --no-renames $env:OASIS_SOURCE_REVISION $checkoutRevision -- @paths
            if ($LASTEXITCODE -eq 0) {
                $buildCompatible = $true
                $buildCompatibility = 'session_only_changes'
                Write-Host 'Executable identique : seuls les diagnostics ou lanceurs ont change. Aucune recompilation.'
            }
        }
    }
    if (!$buildCompatible) {
        if ($Mode -eq 'beta') {throw 'OASIS exige un executable compatible. Utiliser pull_compile_run.bat.'}
        if ($Mode -in @('loop','walk','prism','lod','bench','benchroof','terr','coolprit','chokepoint')) { throw "Diagnostic $Mode refuse : executable non identifie ou entrees de compilation differentes. Utiliser pull_compile_run.bat $Mode." }
        Write-Host 'Attention : executable non identifie ou entrees de compilation differentes. Compilation volontairement ignoree.'
    }
    $env:OASIS_SOURCE_DIRTY = '0'
    & git diff --quiet
    if ($LASTEXITCODE -ne 0) { $env:OASIS_SOURCE_DIRTY = '1' }
    & git diff --cached --quiet
    if ($LASTEXITCODE -ne 0) { $env:OASIS_SOURCE_DIRTY = '1' }
    if ($Mode -in @('loop','walk','prism','lod','bench','benchroof','terr','coolprit','chokepoint') -and $env:OASIS_SOURCE_DIRTY -ne '0') { throw 'Loop refuse : sources modifiees. Committer avant le diagnostic.' }
    $env:OASIS_BETA_NIGHT = if ($Night -and $Mode -eq 'beta') {'1'} else {'0'}
    $env:OASIS_BETA_SUN = if ($Sun -and !$Night -and $Mode -eq 'beta') {'1'} else {'0'}
    $env:OASIS_BETA_MG2_REVIEW = if ($Mg2Review) {'1'} else {'0'}
    $env:OASIS_SESSION_MODE = $Mode
    $env:OASIS_RTX_VERBOSE = if ($VerboseRtx) {'1'} else {'0'}
    $env:OASIS_RTX_TIMELINE = if ($rtxProfile -eq 'timeline') {'1'} else {'0'}
    . (Join-Path $PSScriptRoot 'CacheSession.ps1')
    $cache = Enter-OasisCache -Repo $repo
    $cacheLease = $cache.Lease
    $cacheStarted = $cache.Started
    $managedCache = $cache.Managed
    New-Item -ItemType Directory -Force -Path (Join-Path $repo '.oasis-local') | Out-Null
    if ($Mode -in @('target','beta')) {
        # Free play: no diagnostic directory, automatic capture or session commit.
        if ($Mode -eq 'beta' -and !$Mg2Review) {
            # Only integrated runtime assets are staged; laboratory vehicles stay out.
            Remove-Item Env:OASIS_FABLES_ASSET, Env:OASIS_BIKE_GLB, Env:OASIS_ROCKSTAR_GLB -ErrorAction SilentlyContinue
            $bigred = & (Join-Path $PSScriptRoot 'StageVehicle.ps1') -Vehicle bigred
            $env:OASIS_BIGRED_GLB = $bigred.Model
            $lamp = & (Join-Path $PSScriptRoot 'StageVehicle.ps1') -Vehicle lamp
            $env:OASIS_LAMP_GLB = $lamp.Model
            # Local BASALT journal only; no automatic Git upload or full profiling.
            $env:OASIS_BASALT_LOG = Join-Path $repo '.oasis-local\basalt-latest.log'
            Set-Content -LiteralPath $env:OASIS_BASALT_LOG -Encoding UTF8 -Value "basalt_session revision=$($env:OASIS_SOURCE_REVISION) checkout=$checkoutRevision"
            Remove-Item Env:OASIS_ARCHITECTURAL_BENCH, Env:OASIS_EXPORT_ARCHITECTURE -ErrorAction SilentlyContinue
        }
        if ($Mg2Review) {
            Remove-Item Env:OASIS_FABLES_ASSET, Env:OASIS_BIGRED_GLB, Env:OASIS_BIKE_GLB, Env:OASIS_ROCKSTAR_GLB, Env:OASIS_LAMP_GLB, Env:OASIS_BASALT_LOG -ErrorAction SilentlyContinue
            $stamp = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
            $folder = Join-Path $repo "diagnostics\mg2-review\$stamp-$PID"
            New-Item -ItemType Directory -Force -Path (Join-Path $folder 'live') | Out-Null
            Write-Host "MG2 review : $folder"
            $process = Start-Process -FilePath $exe -WorkingDirectory $bin -ArgumentList @('--interactive','--diagnostic',('"' + $folder + '"')) -Wait -PassThru
            Write-Host "Fin MG2 ($($process.ExitCode)). Journal et captures : $folder"
            exit $process.ExitCode
        }
        $process = Start-Process -FilePath $exe -WorkingDirectory $bin -ArgumentList @('--interactive') -Wait -PassThru
        exit $process.ExitCode
    }
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
    $relative = "diagnostics/sessions/$stamp-$Mode-$PID"
    $folder = Join-Path $repo $relative
    New-Item -ItemType Directory -Path $folder | Out-Null
    if ($Mode -notin @('loop','walk','sun','prism','lod')) { New-Item -ItemType Directory -Path (Join-Path $folder 'live') | Out-Null }
    Write-Host "Session : $folder"
    $profile = $null
    if ($VerboseRtx) {
        if ($Nsight -and $nsys) {$profile=Invoke-OasisNsight -Nsys $nsys -Exe $exe -Bin $bin -Folder $folder -CaptureProfile $rtxProfile}
        else {
            $profile=Invoke-RtxDirect -Exe $exe -Bin $bin -Folder $folder -Profile $rtxProfile
            if ($Nsight) {$profile.error=$nsightUnavailable;$profile.status='unavailable';$Nsight=$false}
        }
        $code=if ($null -eq $profile.application_exit_code) {1} else {$profile.application_exit_code}
    } else {
        $process = Start-Process -FilePath $exe -WorkingDirectory $bin -ArgumentList @('--interactive','--diagnostic',('"' + $folder + '"')) -Wait -PassThru
        $code = $process.ExitCode
    }
    $metadata = [ordered]@{mode=$Mode;revision=$env:OASIS_SOURCE_REVISION;checkout_revision=$checkoutRevision;exe_sha256=$exeHash;build_compatibility=$buildCompatibility;dirty=$env:OASIS_SOURCE_DIRTY;exit_code=$code;date=(Get-Date).ToString('o')}
    if ($Nsight) {
        try {
        $metadata['exit_code'] = $profile.application_exit_code
        $metadata['nsight'] = $profile
        $summary = @('Nsight Systems capture', ('status=' + $profile.status), ('profiler_exit_code=' + $profile.profiler_exit_code), ('report=' + $profile.report), ('sqlite=' + $profile.sqlite), ('version=' + $profile.version), ('trace_sources=' + ($profile.trace_sources -join ',')), ('omitted_options=' + ($profile.omitted_options -join ',')), ('error=' + $profile.error))
        $summary+=@(('application_exit_code='+$profile.application_exit_code),('oasis_log_present='+$profile.oasis_log_present),('application_error='+$profile.application_error),('application_seconds='+$profile.application_seconds),('coverage_complete='+$profile.coverage_complete),('lod_complete='+$profile.lod_complete),('lod_segments='+$profile.lod_segments))
        foreach ($name in @('collector.json','profile.stderr.txt','profile.stdout.txt','survey.stderr.txt','devices.stdout.txt','devices.stderr.txt','metrics.stdout.txt','metrics.stderr.txt','export.stderr.txt')) {
            $file=Join-Path (Join-Path $folder 'nsight') $name
            if (Test-Path -LiteralPath $file) {$summary+=@('', $name);$summary+=@(Get-Content -LiteralPath $file -Tail 35)}
        }
        $survey=Join-Path (Join-Path $folder 'nsight') 'survey.stdout.txt'
        if (Test-Path -LiteralPath $survey -PathType Leaf) {
            # Compact textual survey; raw report stays local.
            $summary+=@('', 'survey.stdout.txt (first 250 lines)')
            $summary+=@(Get-Content -LiteralPath $survey -TotalCount 250)
        }
        # Application Error / WER events can identify the failing module independently of profiler.
        try {
            $since=[datetime]::Parse($profile.started_utc).ToLocalTime()
            $events=@(Get-WinEvent -FilterHashtable @{LogName='Application';Id=1000,1001;StartTime=$since} -ErrorAction SilentlyContinue | Where-Object {$_.Message -match '(?i)OASIS\.exe|nsys\.exe|Nsight'} | Select-Object -First 8)
            foreach ($event in $events) {$summary+=@('',('event_id='+$event.Id),('event_time='+$event.TimeCreated.ToString('o')),$event.Message)}
        } catch {}
        $summary | Set-Content -LiteralPath (Join-Path $folder 'nsight-summary.log') -Encoding UTF8
        } catch {$metadata['nsight_summary_error']=$_.Exception.Message}
    }
    if ($VerboseRtx) {
        $metadata['rtx_profile']=$rtxProfile
        $metadata['rtx']=$profile
        $metadata['exit_code']=$profile.application_exit_code
        try {Write-RtxSummary -Folder $folder -Bin $bin -Meta $metadata -Profile $profile}
        catch {$metadata['summary_error']=$_.Exception.Message}
    }
    $metadata | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath (Join-Path $folder 'session.json') -Encoding UTF8
    if ($VerboseRtx) { Write-Host "Fin OASIS ($code), capture $($profile.status). Journaux : $folder" } else { Write-Host "Fin OASIS ($code). Journaux et captures : $folder" }
    # Consolidate actual runtime material omissions in the post-compile ticket.
    # Diagnostics and provenance metadata remain local.
    try {
        $ticket = Join-Path $repo 'logs\OASIS-materials-post-compile.md'
        $runtimeLog = Join-Path $folder 'OASIS.log'
        if ((Test-Path -LiteralPath $ticket) -and (Test-Path -LiteralPath $runtimeLog)) {
            $content = [IO.File]::ReadAllText($ticket)
            if ($content.Contains("Revision : $env:OASIS_SOURCE_REVISION")) {
                $marker = "## Observations de session"
                $pos = $content.IndexOf($marker,[StringComparison]::Ordinal)
                if ($pos -ge 0) {$content=$content.Substring(0,$pos)}
                $issues = @(Get-Content -LiteralPath $runtimeLog | Where-Object {$_ -match '^(asset_unavailable|asset_texture_missing|material_unclassified|mg2_room_asset_failed|mg2_poster_atlas_failed|mg2_hero_preflight_failed)' } | Sort-Object -Unique)
                $lines = @($marker,"Session : $relative (exit $code)","")
                if($issues.Count){$lines+=@($issues | ForEach-Object {"- $_"})}else{$lines+="Aucune anomalie de ce type dans ce journal."}
                [IO.File]::WriteAllText($ticket,$content.TrimEnd()+"`r`n`r`n"+($lines -join "`r`n")+"`r`n",[Text.UTF8Encoding]::new($false))
                Write-Host "Billet materiaux consolide : $ticket"
            }
        }
    } catch {Write-Host "Billet materiaux : $($_.Exception.Message)"}
    Write-Host 'Diagnostics locaux uniquement. Aucun commit ou push automatique.'
    exit $code
} catch {
    Write-Host "[OASIS] $($_.Exception.Message)"
    exit 1
} finally {
    if ($null -ne $cacheLease) {
        $cacheLease.Dispose()
        if ($managedCache) {
            try { Invoke-OasisCacheMaintenance -Root $env:OASIS_BAKE_CACHE -SessionStart $cacheStarted }
            catch { Write-Warning "Cache maintenance: $($_.Exception.Message)" }
        }
    }
}
) {throw 'Revision locale MOTEUR introuvable.'}
            if ($local -ne $target) {
                & git merge-base --is-ancestor $local $target
                $ancestry = $LASTEXITCODE
                if ($ancestry -eq 0) {
                    Invoke-Checked git @('merge','--ff-only',$target)
                } elseif ($ancestry -eq 1) {
                    # Preserve any divergent commits. Never discard an edited
                    # tracked file or clean local assets, logs or caches.
                    $dirty = & git status --porcelain --untracked-files=no
                    if ($LASTEXITCODE -ne 0) {throw 'Etat local MOTEUR illisible.'}
                    if ($dirty) {throw 'Divergence MOTEUR avec modifications suivies locales : aucune modification ecrasee.'}
                    $stamp = [DateTime]::UtcNow.ToString('yyyyMMdd-HHmmss-fff')
                    $backup = "backup/moteur-$stamp-$($local.Substring(0,8))"
                    Invoke-Checked git @('branch',$backup,$local)
                    Write-Host "[OASIS] Divergence MOTEUR : sauvegarde $backup, synchronisation sur $target"
                    Invoke-Checked git @('reset','--keep',$target)
                } else {throw "git merge-base a echoue ($ancestry)"}
            }
        } else {
            Invoke-Checked git @('pull','--ff-only','origin',$branch)
        }
        Invoke-Checked powershell.exe @('-NoProfile','-ExecutionPolicy','Bypass','-File', (Join-Path $PSScriptRoot 'Build.ps1'),'-Target','all')
    }
    if ($Nsight) {$VerboseRtx=$true}
    if ($Mode -eq 'beta' -and $VerboseRtx) {throw 'BETA est une session libre sans profilage.'}
    $rtxProfile=$null
    if ($VerboseRtx) {
        if ($Mode -eq 'target') {throw 'verbose exige une session avec journal, par exemple cosmos ou lod'}
        $rtxProfile=if ($env:OASIS_RTX_PROFILE) {$env:OASIS_RTX_PROFILE.ToLowerInvariant()} elseif ($Nsight) {'nsight-metrics'} elseif ($Mode -in @('lod','prism')) {'timeline'} else {'nvml'}
        if ($rtxProfile -notin @('nvml','timeline','aftermath','nsight-wddm','nsight-metrics')) {throw "Unknown RTX profile: $rtxProfile"}
        if ($rtxProfile -eq 'timeline' -and $Mode -notin @('lod','prism')) {throw 'timeline exige lod ou prism'}
        . (Join-Path $PSScriptRoot 'RtxSession.ps1')
        $Nsight=$rtxProfile -like 'nsight-*'
        if ($Nsight) {
            . (Join-Path $PSScriptRoot 'NsightSession.ps1')
            try {$nsys=Find-OasisNsys} catch {$nsys=$null;$nsightUnavailable=$_.Exception.Message;Write-Host "Nsight indisponible: $nsightUnavailable"}
        }
    }
    $bin = Join-Path $repo 'build\bin\Release'
    $exe = Join-Path $bin 'OASIS.exe'
    if (!(Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'OASIS.exe absent. Utiliser pull_compile_run.bat.' }
    $sourcePack = Join-Path $repo 'assets\packs\oasis_mg2_v1'
    if (!$Build -and (Test-Path (Join-Path $sourcePack 'pack.json'))) {
        Invoke-Checked cmake @("-DSOURCE_ROOT=$sourcePack", "-DTARGET_ROOT=$bin\packs\oasis_mg2_v1", '-P', (Join-Path $PSScriptRoot 'stage_oasis_mg2.cmake'))
    }
    $dress = Join-Path $repo 'assets\packs\oasis_dressing_v1'
    if (!$Build -and (Test-Path (Join-Path $dress 'wear_rules.json'))) {
        Invoke-Checked cmake @('-E','copy_directory_if_different',$dress,"$bin\packs\oasis_dressing_v1")
    }
    $checkoutRevision = (& git rev-parse HEAD).Trim()
    $buildIdentity = Join-Path $bin 'OASIS.session-revision.json'
    $exeHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $exe).Hash
    if ($Build) {
        @{revision=$checkoutRevision;sha256=$exeHash} | ConvertTo-Json | Set-Content -LiteralPath $buildIdentity -Encoding UTF8
    }
    $env:OASIS_SOURCE_REVISION = 'unknown'
    if (Test-Path -LiteralPath $buildIdentity) {
        $identity = Get-Content -LiteralPath $buildIdentity -Raw | ConvertFrom-Json
        if ($identity.sha256 -eq $exeHash) { $env:OASIS_SOURCE_REVISION = $identity.revision }
    }
    # Keep the actual build revision, even after committing diagnostics.
    # Fail closed: all differences require a build except an explicit list of
    # session-only files that cannot participate in compilation or asset staging.
    $buildCompatible = $env:OASIS_SOURCE_REVISION -eq $checkoutRevision
    $buildCompatibility = if ($buildCompatible) { 'exact_revision' } else { 'unverified' }
    if (!$buildCompatible -and $env:OASIS_SOURCE_REVISION -match '^[0-9a-fA-F]{40}$') {
        & git merge-base --is-ancestor $env:OASIS_SOURCE_REVISION $checkoutRevision
        if ($LASTEXITCODE -eq 0) {
            $paths = @('.', ':(exclude)diagnostics/sessions/**',
                ':(exclude)PLAN_RTX.md',
                ':(exclude)run.bat', ':(exclude)pull_compile_run.bat', ':(exclude)nsight.bat',
                ':(exclude)tools/LaunchSession.ps1', ':(exclude)tools/RunSession.ps1',
                ':(exclude)tools/StageVehicle.ps1', ':(exclude)tools/MaterializeRuntimePackage.py',
                ':(exclude)tools/RtxSession.ps1', ':(exclude)tools/NsightSession.ps1',
                ':(exclude)tools/NsightPassive.ps1', ':(exclude)tools/NsightOneClick.ps1',
                ':(exclude)tools/NsightGpuMetrics.py', ':(exclude)tools/RtxTimeline.py',
                ':(exclude)aftermath.bat', ':(exclude)tools/AftermathSetup.ps1')
            & git diff --quiet --no-ext-diff --no-renames $env:OASIS_SOURCE_REVISION $checkoutRevision -- @paths
            if ($LASTEXITCODE -eq 0) {
                $buildCompatible = $true
                $buildCompatibility = 'session_only_changes'
                Write-Host 'Executable identique : seuls les diagnostics ou lanceurs ont change. Aucune recompilation.'
            }
        }
    }
    if (!$buildCompatible) {
        if ($Mode -eq 'beta') {throw 'OASIS exige un executable compatible. Utiliser pull_compile_run.bat.'}
        if ($Mode -in @('loop','walk','prism','lod','bench','benchroof','terr','coolprit','chokepoint')) { throw "Diagnostic $Mode refuse : executable non identifie ou entrees de compilation differentes. Utiliser pull_compile_run.bat $Mode." }
        Write-Host 'Attention : executable non identifie ou entrees de compilation differentes. Compilation volontairement ignoree.'
    }
    $env:OASIS_SOURCE_DIRTY = '0'
    & git diff --quiet
    if ($LASTEXITCODE -ne 0) { $env:OASIS_SOURCE_DIRTY = '1' }
    & git diff --cached --quiet
    if ($LASTEXITCODE -ne 0) { $env:OASIS_SOURCE_DIRTY = '1' }
    if ($Mode -in @('loop','walk','prism','lod','bench','benchroof','terr','coolprit','chokepoint') -and $env:OASIS_SOURCE_DIRTY -ne '0') { throw 'Loop refuse : sources modifiees. Committer avant le diagnostic.' }
    $env:OASIS_BETA_NIGHT = if ($Night -and $Mode -eq 'beta') {'1'} else {'0'}
    $env:OASIS_BETA_SUN = if ($Sun -and !$Night -and $Mode -eq 'beta') {'1'} else {'0'}
    $env:OASIS_BETA_MG2_REVIEW = if ($Mg2Review) {'1'} else {'0'}
    $env:OASIS_SESSION_MODE = $Mode
    $env:OASIS_RTX_VERBOSE = if ($VerboseRtx) {'1'} else {'0'}
    $env:OASIS_RTX_TIMELINE = if ($rtxProfile -eq 'timeline') {'1'} else {'0'}
    . (Join-Path $PSScriptRoot 'CacheSession.ps1')
    $cache = Enter-OasisCache -Repo $repo
    $cacheLease = $cache.Lease
    $cacheStarted = $cache.Started
    $managedCache = $cache.Managed
    New-Item -ItemType Directory -Force -Path (Join-Path $repo '.oasis-local') | Out-Null
    if ($Mode -in @('target','beta')) {
        # Free play: no diagnostic directory, automatic capture or session commit.
        if ($Mode -eq 'beta' -and !$Mg2Review) {
            # Only integrated runtime assets are staged; laboratory vehicles stay out.
            Remove-Item Env:OASIS_FABLES_ASSET, Env:OASIS_BIKE_GLB, Env:OASIS_ROCKSTAR_GLB -ErrorAction SilentlyContinue
            $bigred = & (Join-Path $PSScriptRoot 'StageVehicle.ps1') -Vehicle bigred
            $env:OASIS_BIGRED_GLB = $bigred.Model
            $lamp = & (Join-Path $PSScriptRoot 'StageVehicle.ps1') -Vehicle lamp
            $env:OASIS_LAMP_GLB = $lamp.Model
            # Local BASALT journal only; no automatic Git upload or full profiling.
            $env:OASIS_BASALT_LOG = Join-Path $repo '.oasis-local\basalt-latest.log'
            Set-Content -LiteralPath $env:OASIS_BASALT_LOG -Encoding UTF8 -Value "basalt_session revision=$($env:OASIS_SOURCE_REVISION) checkout=$checkoutRevision"
            Remove-Item Env:OASIS_ARCHITECTURAL_BENCH, Env:OASIS_EXPORT_ARCHITECTURE -ErrorAction SilentlyContinue
        }
        if ($Mg2Review) {
            Remove-Item Env:OASIS_FABLES_ASSET, Env:OASIS_BIGRED_GLB, Env:OASIS_BIKE_GLB, Env:OASIS_ROCKSTAR_GLB, Env:OASIS_LAMP_GLB, Env:OASIS_BASALT_LOG -ErrorAction SilentlyContinue
            $stamp = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
            $folder = Join-Path $repo "diagnostics\mg2-review\$stamp-$PID"
            New-Item -ItemType Directory -Force -Path (Join-Path $folder 'live') | Out-Null
            Write-Host "MG2 review : $folder"
            $process = Start-Process -FilePath $exe -WorkingDirectory $bin -ArgumentList @('--interactive','--diagnostic',('"' + $folder + '"')) -Wait -PassThru
            Write-Host "Fin MG2 ($($process.ExitCode)). Journal et captures : $folder"
            exit $process.ExitCode
        }
        $process = Start-Process -FilePath $exe -WorkingDirectory $bin -ArgumentList @('--interactive') -Wait -PassThru
        exit $process.ExitCode
    }
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
    $relative = "diagnostics/sessions/$stamp-$Mode-$PID"
    $folder = Join-Path $repo $relative
    New-Item -ItemType Directory -Path $folder | Out-Null
    if ($Mode -notin @('loop','walk','sun','prism','lod')) { New-Item -ItemType Directory -Path (Join-Path $folder 'live') | Out-Null }
    Write-Host "Session : $folder"
    $profile = $null
    if ($VerboseRtx) {
        if ($Nsight -and $nsys) {$profile=Invoke-OasisNsight -Nsys $nsys -Exe $exe -Bin $bin -Folder $folder -CaptureProfile $rtxProfile}
        else {
            $profile=Invoke-RtxDirect -Exe $exe -Bin $bin -Folder $folder -Profile $rtxProfile
            if ($Nsight) {$profile.error=$nsightUnavailable;$profile.status='unavailable';$Nsight=$false}
        }
        $code=if ($null -eq $profile.application_exit_code) {1} else {$profile.application_exit_code}
    } else {
        $process = Start-Process -FilePath $exe -WorkingDirectory $bin -ArgumentList @('--interactive','--diagnostic',('"' + $folder + '"')) -Wait -PassThru
        $code = $process.ExitCode
    }
    $metadata = [ordered]@{mode=$Mode;revision=$env:OASIS_SOURCE_REVISION;checkout_revision=$checkoutRevision;exe_sha256=$exeHash;build_compatibility=$buildCompatibility;dirty=$env:OASIS_SOURCE_DIRTY;exit_code=$code;date=(Get-Date).ToString('o')}
    if ($Nsight) {
        try {
        $metadata['exit_code'] = $profile.application_exit_code
        $metadata['nsight'] = $profile
        $summary = @('Nsight Systems capture', ('status=' + $profile.status), ('profiler_exit_code=' + $profile.profiler_exit_code), ('report=' + $profile.report), ('sqlite=' + $profile.sqlite), ('version=' + $profile.version), ('trace_sources=' + ($profile.trace_sources -join ',')), ('omitted_options=' + ($profile.omitted_options -join ',')), ('error=' + $profile.error))
        $summary+=@(('application_exit_code='+$profile.application_exit_code),('oasis_log_present='+$profile.oasis_log_present),('application_error='+$profile.application_error),('application_seconds='+$profile.application_seconds),('coverage_complete='+$profile.coverage_complete),('lod_complete='+$profile.lod_complete),('lod_segments='+$profile.lod_segments))
        foreach ($name in @('collector.json','profile.stderr.txt','profile.stdout.txt','survey.stderr.txt','devices.stdout.txt','devices.stderr.txt','metrics.stdout.txt','metrics.stderr.txt','export.stderr.txt')) {
            $file=Join-Path (Join-Path $folder 'nsight') $name
            if (Test-Path -LiteralPath $file) {$summary+=@('', $name);$summary+=@(Get-Content -LiteralPath $file -Tail 35)}
        }
        $survey=Join-Path (Join-Path $folder 'nsight') 'survey.stdout.txt'
        if (Test-Path -LiteralPath $survey -PathType Leaf) {
            # Compact textual survey; raw report stays local.
            $summary+=@('', 'survey.stdout.txt (first 250 lines)')
            $summary+=@(Get-Content -LiteralPath $survey -TotalCount 250)
        }
        # Application Error / WER events can identify the failing module independently of profiler.
        try {
            $since=[datetime]::Parse($profile.started_utc).ToLocalTime()
            $events=@(Get-WinEvent -FilterHashtable @{LogName='Application';Id=1000,1001;StartTime=$since} -ErrorAction SilentlyContinue | Where-Object {$_.Message -match '(?i)OASIS\.exe|nsys\.exe|Nsight'} | Select-Object -First 8)
            foreach ($event in $events) {$summary+=@('',('event_id='+$event.Id),('event_time='+$event.TimeCreated.ToString('o')),$event.Message)}
        } catch {}
        $summary | Set-Content -LiteralPath (Join-Path $folder 'nsight-summary.log') -Encoding UTF8
        } catch {$metadata['nsight_summary_error']=$_.Exception.Message}
    }
    if ($VerboseRtx) {
        $metadata['rtx_profile']=$rtxProfile
        $metadata['rtx']=$profile
        $metadata['exit_code']=$profile.application_exit_code
        try {Write-RtxSummary -Folder $folder -Bin $bin -Meta $metadata -Profile $profile}
        catch {$metadata['summary_error']=$_.Exception.Message}
    }
    $metadata | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath (Join-Path $folder 'session.json') -Encoding UTF8
    if ($VerboseRtx) { Write-Host "Fin OASIS ($code), capture $($profile.status). Journaux : $folder" } else { Write-Host "Fin OASIS ($code). Journaux et captures : $folder" }
    # Consolidate actual runtime material omissions in the post-compile ticket.
    # Diagnostics and provenance metadata remain local.
    try {
        $ticket = Join-Path $repo 'logs\OASIS-materials-post-compile.md'
        $runtimeLog = Join-Path $folder 'OASIS.log'
        if ((Test-Path -LiteralPath $ticket) -and (Test-Path -LiteralPath $runtimeLog)) {
            $content = [IO.File]::ReadAllText($ticket)
            if ($content.Contains("Revision : $env:OASIS_SOURCE_REVISION")) {
                $marker = "## Observations de session"
                $pos = $content.IndexOf($marker,[StringComparison]::Ordinal)
                if ($pos -ge 0) {$content=$content.Substring(0,$pos)}
                $issues = @(Get-Content -LiteralPath $runtimeLog | Where-Object {$_ -match '^(asset_unavailable|asset_texture_missing|material_unclassified|mg2_room_asset_failed|mg2_poster_atlas_failed|mg2_hero_preflight_failed)' } | Sort-Object -Unique)
                $lines = @($marker,"Session : $relative (exit $code)","")
                if($issues.Count){$lines+=@($issues | ForEach-Object {"- $_"})}else{$lines+="Aucune anomalie de ce type dans ce journal."}
                [IO.File]::WriteAllText($ticket,$content.TrimEnd()+"`r`n`r`n"+($lines -join "`r`n")+"`r`n",[Text.UTF8Encoding]::new($false))
                Write-Host "Billet materiaux consolide : $ticket"
            }
        }
    } catch {Write-Host "Billet materiaux : $($_.Exception.Message)"}
    Write-Host 'Diagnostics locaux uniquement. Aucun commit ou push automatique.'
    exit $code
} catch {
    Write-Host "[OASIS] $($_.Exception.Message)"
    exit 1
} finally {
    if ($null -ne $cacheLease) {
        $cacheLease.Dispose()
        if ($managedCache) {
            try { Invoke-OasisCacheMaintenance -Root $env:OASIS_BAKE_CACHE -SessionStart $cacheStarted }
            catch { Write-Warning "Cache maintenance: $($_.Exception.Message)" }
        }
    }
}
