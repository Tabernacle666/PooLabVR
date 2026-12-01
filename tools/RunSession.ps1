param([switch]$Build, [string]$Mode = 'cosmos', [switch]$Nsight, [switch]$Auto, [switch]$VerboseRtx, [string]$Vehicle)
$ErrorActionPreference = 'Stop'
if ([string]::IsNullOrWhiteSpace($Mode)) { $Mode = 'cosmos' }
$Mode = $Mode.ToLowerInvariant()
$vehicleSession = $Mode -in @('drive','demo')
if (!$vehicleSession -and $Mode -notin @('cosmos','foret','bureau','hall','loop','walk','sun','prism','lod','bench','benchroof','terr','coolprit','chokepoint','target')) {
    Write-Host 'Usage: pull_compile_run.bat ou run.bat cosmos|foret|bureau|loop|walk|sun|prism|lod|bench|benchroof|terr|coolprit|chokepoint|target'
    exit 2
}
$repo = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $repo
function Invoke-Checked([string]$Program, [string[]]$Arguments) {
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Program a echoue ($LASTEXITCODE)" }
}
$phase = 'verification du depot'
try {
    $branch = (& git branch --show-current).Trim()
    if ($LASTEXITCODE -ne 0 -or $branch -notin @('main','lab/vehicules')) { throw 'Ce lanceur exige main ou lab/vehicules.' }
    if ($vehicleSession) {
        if ($Vehicle -notin @('bike','bigred','truck') -and !($Mode -eq 'drive' -and $Vehicle -eq 'all')) { throw "Vehicule inconnu : $Vehicle." }
        if ($Nsight -or $VerboseRtx) { throw 'Cette session utilise le journal vehicule.' }
    }
    if ($Build) {
        $env:GIT_TERMINAL_PROMPT = '0'
        $env:GCM_INTERACTIVE = 'Never'
        $phase = 'mise a jour Git'
        Invoke-Checked git @('pull','--ff-only','origin',$branch)
        $phase = 'compilation Windows'
        Invoke-Checked powershell.exe @('-NoProfile','-ExecutionPolicy','Bypass','-File', (Join-Path $PSScriptRoot 'Build.ps1'),'-Target','all')
    }
    if ($Nsight) {$VerboseRtx=$true}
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
    $phase = 'verification de OASIS.exe'
    $bin = Join-Path $repo 'build\bin\Release'
    $exe = Join-Path $bin 'OASIS.exe'
    if (!(Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'OASIS.exe absent. Utiliser pull_compile_run.bat.' }
    if ($vehicleSession) {
        $env:OASIS_VEHICLE = $Vehicle
        $stage = Join-Path $PSScriptRoot 'StageVehicle.ps1'
        $phase = 'preparation du lampadaire'
        $lamp = & $stage -Vehicle lamp
        $env:OASIS_LAMP_GLB = $lamp.Model
        foreach ($kind in @('hydrant','shelter','shed')) {
            $phase = "preparation du decor $kind"
            $asset = & $stage -Vehicle $kind
            [Environment]::SetEnvironmentVariable('OASIS_' + $kind.ToUpperInvariant() + '_MODEL', $asset.Model)
        }
        if ($Vehicle -eq 'all') {
            if ($Mode -eq 'drive') {
                $phase = 'preparation de la rue 1994'
                $street = & $stage -Vehicle street
                $env:OASIS_STREET_SURFACES = $street.Model
                $phase = 'preparation du livre de La Fontaine'
                $book = & $stage -Vehicle book
                $env:OASIS_FABLES_ASSET = $book.Model
            }
            foreach ($kind in @('bike','bigred','truck')) {
                $phase = "preparation du vehicule $kind"
                $asset = & $stage -Vehicle $kind
                [Environment]::SetEnvironmentVariable('OASIS_' + $kind.ToUpperInvariant() + '_GLB', $asset.Model)
            }
        } else {
            $phase = "preparation du vehicule $Vehicle"
            $asset = & $stage -Vehicle $Vehicle
            $env:OASIS_VEHICLE_GLB = $asset.Model
        }
    }
    $sourcePack = Join-Path $repo 'assets\packs\oasis_mg2_v1'
    if (!$vehicleSession -and !$Build -and (Test-Path (Join-Path $sourcePack 'pack.json'))) {
        Invoke-Checked cmake @("-DSOURCE_ROOT=$sourcePack", "-DTARGET_ROOT=$bin\packs\oasis_mg2_v1", '-P', (Join-Path $PSScriptRoot 'stage_oasis_mg2.cmake'))
    }
    $dress = Join-Path $repo 'assets\packs\oasis_dressing_v1'
    if (!$vehicleSession -and !$Build -and (Test-Path (Join-Path $dress 'wear_rules.json'))) {
        Invoke-Checked cmake @('-E','copy_directory_if_different',$dress,"$bin\packs\oasis_dressing_v1")
    }
    $phase = 'verification de la revision compilee'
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
                ':(exclude)tools/StageVehicle.ps1',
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
        if ($vehicleSession -or $Mode -in @('loop','walk','prism','lod','bench','benchroof','terr','coolprit','chokepoint')) { throw "Diagnostic $Mode refuse : executable non identifie ou entrees de compilation differentes. Utiliser pull_compile_run.bat $Mode." }
        Write-Host 'Attention : executable non identifie ou entrees de compilation differentes. Compilation volontairement ignoree.'
    }
    $env:OASIS_SOURCE_DIRTY = '0'
    & git diff --quiet
    if ($LASTEXITCODE -ne 0) { $env:OASIS_SOURCE_DIRTY = '1' }
    & git diff --cached --quiet
    if ($LASTEXITCODE -ne 0) { $env:OASIS_SOURCE_DIRTY = '1' }
    if ($Mode -in @('loop','walk','prism','lod','bench','benchroof','terr','coolprit','chokepoint') -and $env:OASIS_SOURCE_DIRTY -ne '0') { throw 'Loop refuse : sources modifiees. Committer avant le diagnostic.' }
    $env:OASIS_SESSION_MODE = $Mode
    $env:OASIS_RTX_VERBOSE = if ($VerboseRtx) {'1'} else {'0'}
    $env:OASIS_RTX_TIMELINE = if ($rtxProfile -eq 'timeline') {'1'} else {'0'}
    if ([string]::IsNullOrWhiteSpace($env:OASIS_BAKE_CACHE)) {
        $env:OASIS_BAKE_CACHE = Join-Path $repo '.oasis-local\cache\session-bake'
    }
    New-Item -ItemType Directory -Force -Path $env:OASIS_BAKE_CACHE | Out-Null
    if ($Mode -eq 'target') {
        # Free play: no diagnostic directory, capture or session commit.
        $process = Start-Process -FilePath $exe -WorkingDirectory $bin -ArgumentList @('--interactive') -Wait -PassThru
        exit $process.ExitCode
    }
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
    $relative = "diagnostics/sessions/$stamp-$Mode-$PID"
    $folder = Join-Path $repo $relative
    New-Item -ItemType Directory -Path $folder | Out-Null
    if ($Mode -notin @('loop','walk','sun','prism','lod')) { New-Item -ItemType Directory -Path (Join-Path $folder 'live') | Out-Null }
    Write-Host "Session : $folder"
    $phase = 'demarrage de OASIS.exe'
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
    $metadata = [ordered]@{mode=$Mode;vehicle=$Vehicle;revision=$env:OASIS_SOURCE_REVISION;checkout_revision=$checkoutRevision;exe_sha256=$exeHash;build_compatibility=$buildCompatibility;dirty=$env:OASIS_SOURCE_DIRTY;exit_code=$code;date=(Get-Date).ToString('o')}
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
    if ($vehicleSession) {
        if ($code -ne 0) {
            $runtimeLog = Join-Path $folder 'OASIS.log'
            if (Test-Path -LiteralPath $runtimeLog -PathType Leaf) {
                Write-Host "[OASIS] Dernieres lignes de $runtimeLog"
                Get-Content -LiteralPath $runtimeLog -Tail 12 | ForEach-Object { Write-Host $_ }
            }
        }
        exit $code
    }
    # Consolidate actual runtime material omissions in the post-compile ticket.
    # The session commit continues to contain logs and metadata only.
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
    $comment = if ($Auto -or $VerboseRtx) { '' } else { Read-Host 'Commentaire du commit local (Entree = commentaire automatique)' }
    if ([string]::IsNullOrWhiteSpace($comment)) { $comment = "OASIS session $Mode $stamp (exit $code)" ; if ($VerboseRtx) { $comment = "OASIS RTX $rtxProfile $Mode $stamp (app exit $code; capture $($profile.status))" } }
    # Only session logs and provenance metadata belong in Git.
    # Other modes may retain local screenshots. Loop never creates them.
    $files = @(Get-ChildItem -LiteralPath $folder -File | Where-Object { $_.Extension -eq '.log' -or $_.Name -eq 'session.json' } | ForEach-Object { $_.FullName })
    if ($files.Count -eq 0) { throw 'Aucun journal de session a commiter.' }
    Invoke-Checked git (@('add','--') + $files)
    $messageFile = [IO.Path]::GetTempFileName()
    try {
        [IO.File]::WriteAllText($messageFile,$comment,[Text.UTF8Encoding]::new($false))
        # --only excludes all unrelated staged files.
        Invoke-Checked git (@('commit','--only','-F',$messageFile,'--') + $files)
    } finally { Remove-Item -LiteralPath $messageFile -Force -ErrorAction SilentlyContinue }
    Write-Host 'Commit LOCAL : journaux et metadata uniquement. Captures conservees localement.'
    Write-Host 'Aucun push automatique. Verifier et publier dans GitHub Desktop.'
    exit $code
} catch {
    Write-Host "[OASIS] $phase - $($_.Exception.Message)"
    exit 1
}
