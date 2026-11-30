# Common batch argument parser. No renderer settings are changed by verbose.
param([switch]$Build,[switch]$SelfTest)
$ErrorActionPreference='Stop'
function Resolve-OasisArgs([string]$First,[string]$Second,[string]$Third,[bool]$IsBuild) {
    if ($First -in @('drive','demo')) {
        if ($Third -or ($Second -notin @('bike','bigred','truck') -and !($First -ieq 'drive' -and $Second -ieq 'all'))) {
            throw 'Usage: run.bat drive bike|bigred|truck|all or demo bike|bigred|truck'
        }
        return [pscustomobject]@{Mode=$First.ToLowerInvariant();Vehicle=$Second.ToLowerInvariant();VerboseRtx=$false}
    }
    $mode='cosmos';$verboseRtx=$false
    if ($Third) {throw 'Too many arguments. Usage: [mode] [verbose]'}
    if ($First -ieq 'verbose') {
        if ($Second) {throw 'verbose alone selects cosmos; use mode verbose for other modes'}
        $verboseRtx=$true
    } elseif ($First) {$mode=$First.ToLowerInvariant()}
    if ($mode -notin @('cosmos','foret','bureau','hall','loop','walk','sun','prism','lod','bench','benchroof','terr','coolprit','chokepoint','target')) {throw "Unknown mode: $mode"}
    if ($Second -ieq 'verbose') {$verboseRtx=$true}
    elseif ($Second) {throw 'Second argument must be verbose'}
    if ($verboseRtx -and $mode -eq 'target') {throw 'verbose requires a diagnostic session; use cosmos instead of target'}
    [pscustomobject]@{Mode=$mode;Vehicle=$null;VerboseRtx=$verboseRtx}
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
        @{a='';b='';build=$false;mode='cosmos';v=$false}
    )
    foreach ($t in $tests) {
        $r=Resolve-OasisArgs $t.a $t.b '' $t.build
        if ($r.Mode -ne $t.mode -or $r.VerboseRtx -ne $t.v) {throw 'Launcher argument self-test failed'}
    }
    foreach ($t in @(@{a='target';b='verbose';c='';build=$false},@{a='lod';b='verbose';c='extra';build=$false},@{a='lod';b='hybrid';c='';build=$true},@{a='lod';b='baseline';c='';build=$false},@{a='unknown';b='';c='';build=$false})) {
        $rejected=$false
        try {$null=Resolve-OasisArgs $t.a $t.b $t.c $t.build} catch {$rejected=$true}
        if (!$rejected) {throw 'Launcher accepted invalid arguments'}
    }
    foreach ($mode in @('drive','demo')) {
        foreach ($vehicle in @('bike','bigred','truck')) {
            $r=Resolve-OasisArgs $mode $vehicle '' $false
            if ($r.Mode -ne $mode -or $r.Vehicle -ne $vehicle -or $r.VerboseRtx) {
                throw 'Vehicle argument self-test failed'
            }
        }
        foreach ($arguments in @(@{vehicle='';extra=''},@{vehicle='car';extra=''},@{vehicle='bike';extra='verbose'})) {
            $rejected=$false
            try {$null=Resolve-OasisArgs $mode $arguments.vehicle $arguments.extra $false} catch {$rejected=$true}
            if (!$rejected) {throw 'Launcher accepted invalid vehicle arguments'}
        }
    }
    $yard=Resolve-OasisArgs 'drive' 'all' '' $false
    if ($yard.Mode -ne 'drive' -or $yard.Vehicle -ne 'all') {throw 'Vehicle yard arguments'}
    $rejected=$false
    try {$null=Resolve-OasisArgs 'demo' 'all' '' $false} catch {$rejected=$true}
    if (!$rejected) {throw 'Vehicle yard must use drive'}
    # Real Windows PowerShell parser, never execute these scripts in self-test.
    foreach ($name in @('LaunchSession.ps1','RunSession.ps1','RtxSession.ps1','NsightSession.ps1','NsightPassive.ps1','NsightOneClick.ps1','AftermathSetup.ps1','StageVehicle.ps1')) {
        $tokens=$null;$errors=$null
        $null=[System.Management.Automation.Language.Parser]::ParseFile((Join-Path $PSScriptRoot $name),[ref]$tokens,[ref]$errors)
        if ($errors.Count) {throw "$name syntax: $($errors -join '; ')"}
    }
    Write-Host 'RTX launcher self-test: arguments and PowerShell syntax OK.'
}
try {
    if ($SelfTest) {Test-OasisLauncher;exit 0}
    $r=Resolve-OasisArgs $env:OASIS_LAUNCH_FIRST $env:OASIS_LAUNCH_SECOND $env:OASIS_LAUNCH_THIRD ([bool]$Build)
    if ($r.VerboseRtx) {Test-OasisLauncher}
    $opts=@{Mode=$r.Mode;Vehicle=$r.Vehicle;Build=[bool]$Build;VerboseRtx=[bool]$r.VerboseRtx}
    & (Join-Path $PSScriptRoot 'RunSession.ps1') @opts
    exit $LASTEXITCODE
} catch {Write-Host "[OASIS LAUNCH] $($_.Exception.Message)";exit 2}
