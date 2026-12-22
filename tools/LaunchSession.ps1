# Common batch argument parser. No renderer settings are changed by verbose.
param([switch]$Build,[switch]$SelfTest)
$ErrorActionPreference='Stop'
function Resolve-OasisArgs([string]$First,[string]$Second,[string]$Third,[bool]$IsBuild,[string]$Fourth='', [string]$Fifth='', [string]$Sixth='') {
    $mode='beta';$verboseRtx=$false;$night=$false;$sun=$false;$mg2Review=$false
    if ($First -iin @('benchmark','bake')) {
        [int]$radius=0
        $tree='low'
        $usage='Usage: run.bat benchmark|bake radius N [empty|ground|grass|trees|lightpole|offices | tree none|low|med|high|max]'
        if ($Second -ieq 'radius') {
            if (-not ([int]::TryParse($Third,[ref]$radius))) {throw $usage}
            if ($First -ieq 'benchmark' -and $Fourth -in @('empty','ground','grass','trees','lightpole','ligthpole','offices') -and -not $Fifth) {
                $tree=$Fourth.ToLowerInvariant()
                if ($tree -eq 'ligthpole') {$tree='lightpole'}
            } elseif ($Fourth -or $Fifth) {
                if ($Fourth -ine 'tree' -or $Fifth -notin @('none','low','med','high','max')) {throw $usage}
                $tree=$Fifth.ToLowerInvariant()
            }
        } elseif ($Third -or $Fourth -or $Fifth -or -not ([int]::TryParse($Second,[ref]$radius))) {throw $usage}
        if ($radius -le 0 -or $Sixth) {throw $usage}
        return [pscustomobject]@{Mode='beta';VerboseRtx=$false;Night=$false;Sun=$true;Mg2Review=$false;PlanetBenchmarkKm=$radius;PlanetBenchmarkTree=$tree;PlanetBakeOnly=($First -ieq 'bake')}
    }
    if ($Fourth -or $Fifth -or $Sixth) {throw 'Unexpected launch arguments'}
    if ($First -ieq 'verbose') {
        if ($Second) {throw 'verbose alone selects cosmos; use mode verbose for other modes'}
        $mode='cosmos';$verboseRtx=$true
    } elseif ($First) {$mode=$First.ToLowerInvariant()}
    if ($mode -notin @('cosmos','foret','bureau','hall','loop','walk','sun','prism','lod','bench','benchroof','terr','coolprit','chokepoint','target','beta')) {throw "Unknown mode: $mode"}
    if ($Second -ieq 'verbose') {$verboseRtx=$true}
    elseif ($Second -ieq 'night' -and $mode -eq 'beta') {$night=$true}
    elseif ($Second -ieq 'sun' -and $mode -eq 'beta') {$sun=$true}
    elseif ($Second) {throw 'Second argument must be verbose, or night/sun for beta'}
    if ($Third) {
        if ($mode -eq 'beta' -and $sun -and $Third -ieq 'mg2') {$mg2Review=$true}
        else {throw 'Third argument is supported only for beta sun mg2'}
    }
    if ($verboseRtx -and $mode -in @('target','beta')) {throw 'verbose requires a diagnostic session; use cosmos instead'}
    [pscustomobject]@{Mode=$mode;VerboseRtx=$verboseRtx;Night=$night;Sun=$sun;Mg2Review=$mg2Review;PlanetBenchmarkKm=0;PlanetBenchmarkTree='low';PlanetBakeOnly=$false}
}
function Test-OasisLauncher {
    $tests=@(
        @{a='lod';b='verbose';build=$true;mode='lod';v=$true},
        @{a='lod';b='verbose';build=$false;mode='lod';v=$true},
        @{a='verbose';b='';build=$false;mode='cosmos';v=$true},
        @{a='verbose';b='';build=$true;mode='cosmos';v=$true},
        @{a='lod';b='';build=$false;mode='lod';v=$false},
        @{a='bench';b='';build=$true;mode='bench';v=$false},
        @{a='benchroof';b='';build=$false;mode='benchroof';v=$false},
        @{a='terr';b='';build=$true;mode='terr';v=$false},
        @{a='coolprit';b='';build=$true;mode='coolprit';v=$false},
        @{a='coolprit';b='';build=$false;mode='coolprit';v=$false},
        @{a='chokepoint';b='';build=$true;mode='chokepoint';v=$false},
        @{a='beta';b='';build=$true;mode='beta';v=$false},
        @{a='beta';b='';build=$false;mode='beta';v=$false},
        @{a='';b='';build=$false;mode='beta';v=$false},
        @{a='';b='';build=$true;mode='beta';v=$false}
    )
    foreach ($t in $tests) {
        $r=Resolve-OasisArgs $t.a $t.b '' $t.build
        if ($r.Mode -ne $t.mode -or $r.VerboseRtx -ne $t.v) {throw 'Launcher argument self-test failed'}
    }
    foreach ($t in @(@{a='target';b='verbose';c='';build=$false},@{a='beta';b='verbose';c='';build=$false},@{a='lod';b='verbose';c='extra';build=$false},@{a='lod';b='hybrid';c='';build=$true},@{a='lod';b='baseline';c='';build=$false},@{a='unknown';b='';c='';build=$false})) {
        $rejected=$false
        try {$null=Resolve-OasisArgs $t.a $t.b $t.c $t.build} catch {$rejected=$true}
        if (!$rejected) {throw 'Launcher accepted invalid arguments'}
    }
    $nightTest=Resolve-OasisArgs 'beta' 'night' '' $true
    if (!$nightTest.Night -or $nightTest.Mode -ne 'beta') {throw 'BETA night argument self-test failed'}
    foreach ($buildMode in @($true,$false)) {
        $sunTest=Resolve-OasisArgs 'beta' 'sun' '' $buildMode
        if (!$sunTest.Sun -or $sunTest.Night -or $sunTest.Mg2Review -or $sunTest.Mode -ne 'beta') {throw 'BETA sun argument self-test failed'}
        $mg2Test=Resolve-OasisArgs 'beta' 'sun' 'mg2' $buildMode
        if (!$mg2Test.Mg2Review -or !$mg2Test.Sun -or $mg2Test.Night) {throw 'BETA sun mg2 argument self-test failed'}
    }
    # Real Windows PowerShell parser, never execute these scripts in self-test.
    foreach ($name in @('LaunchSession.ps1','Kenogami.ps1','RunSession.ps1','CacheSession.ps1','StageVehicle.ps1','RtxSession.ps1','NsightSession.ps1','NsightPassive.ps1','NsightOneClick.ps1','AftermathSetup.ps1')) {
        $tokens=$null;$errors=$null
        $null=[System.Management.Automation.Language.Parser]::ParseFile((Join-Path $PSScriptRoot $name),[ref]$tokens,[ref]$errors)
        if ($errors.Count) {throw "$name syntax: $($errors -join '; ')"}
    }
    Write-Host 'RTX launcher self-test: arguments and PowerShell syntax OK.'
}
try {
    if ($SelfTest) {Test-OasisLauncher;exit 0}
    if (!$Build -and !$env:OASIS_LAUNCH_FIRST) { Remove-Item Env:OASIS_KENO -ErrorAction SilentlyContinue }
    if (!$Build -and $env:OASIS_LAUNCH_FIRST -iin @('aventure','chantier','plage','riviere','bassin','champs','boise')) {
        $env:OASIS_KENO = $env:OASIS_LAUNCH_FIRST
        $env:OASIS_LAUNCH_FIRST = $null
    }
    $r=Resolve-OasisArgs $env:OASIS_LAUNCH_FIRST $env:OASIS_LAUNCH_SECOND $env:OASIS_LAUNCH_THIRD ([bool]$Build) $env:OASIS_LAUNCH_FOURTH $env:OASIS_LAUNCH_FIFTH $env:OASIS_LAUNCH_SIXTH
    if ($r.VerboseRtx) {Test-OasisLauncher}
    $opts=@{Mode=$r.Mode;Build=[bool]$Build;VerboseRtx=[bool]$r.VerboseRtx;Night=[bool]$r.Night;Sun=[bool]$r.Sun;Mg2Review=[bool]$r.Mg2Review;PlanetBenchmarkKm=[int]$r.PlanetBenchmarkKm;PlanetBenchmarkTree=[string]$r.PlanetBenchmarkTree;PlanetBakeOnly=[bool]$r.PlanetBakeOnly}
    & (Join-Path $PSScriptRoot 'RunSession.ps1') @opts
    exit $LASTEXITCODE
} catch {Write-Host "[OASIS LAUNCH] $($_.Exception.Message)";exit 2}
