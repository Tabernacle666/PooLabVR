# Independent 30-second system-wide WDDM ETW capture. No target application.
param([Parameter(Mandatory=$true)][string]$Nsys,[Parameter(Mandatory=$true)][string]$Folder)
$ErrorActionPreference='Stop'
$dir=Join-Path $Folder 'nsight'
$meta=[ordered]@{status='waiting_for_application';exit_code=$null;arguments=@();start_utc=$null;end_utc=$null;error=$null}
try {
    $pidFile=Join-Path $dir 'application.pid'
    $done=Join-Path $dir 'application.done'
    $deadline=(Get-Date).AddSeconds(30)
    while (!(Test-Path -LiteralPath $pidFile)) {
        if ((Test-Path -LiteralPath $done) -or (Get-Date) -ge $deadline) {throw 'OASIS process not started'}
        Start-Sleep -Milliseconds 200
    }
    $appId=[int](Get-Content -LiteralPath $pidFile -Raw)
    if (!(Get-Process -Id $appId -ErrorAction SilentlyContinue) -or (Test-Path -LiteralPath $done)) {throw 'OASIS process already exited'}
    $helpOut=Join-Path $dir 'help.stdout.txt'
    $helpErr=Join-Path $dir 'help.stderr.txt'
    $h=Start-Process -FilePath $Nsys -ArgumentList @('profile','--help') -RedirectStandardOutput $helpOut -RedirectStandardError $helpErr -PassThru -Wait
    $help=(Get-Content -LiteralPath $helpOut -Raw)+' '+(Get-Content -LiteralPath $helpErr -Raw)
    if ($h.ExitCode -ne 0 -or $help -notmatch '(?<![\w-])--duration(?![\w-])') {throw 'Nsight CLI capability check failed'}
    $args=@('profile','--trace=wddm','--duration=30')
    foreach ($arg in @('--sample=none','--cpuctxsw=none','--wddm-memory-trace=false','--wddm-additional-events=false')) {
        $flag=($arg -split '=',2)[0]
        if ($help -match ('(?<![\w-])'+[regex]::Escape($flag)+'(?![\w-])')) {$args+=$arg}
    }
    $args+=@('--output',('"'+(Join-Path $dir 'OASIS')+'"'))
    if (!(Get-Process -Id $appId -ErrorAction SilentlyContinue) -or (Test-Path -LiteralPath $done)) {throw 'OASIS exited before capture'}
    $meta.arguments=$args
    $meta.status='recording'
    $meta.start_utc=(Get-Date).ToUniversalTime().ToString('o')
    $p=Start-Process -FilePath $Nsys -ArgumentList $args -RedirectStandardOutput (Join-Path $dir 'profile.stdout.txt') -RedirectStandardError (Join-Path $dir 'profile.stderr.txt') -PassThru -Wait
    $meta.exit_code=$p.ExitCode
    $meta.status=if ($p.ExitCode -eq 0) {'finished'} else {'profiler_failed'}
} catch {$meta.error=$_.Exception.Message;$meta.status='failed'}
finally {
    $meta.end_utc=(Get-Date).ToUniversalTime().ToString('o')
    $meta | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $dir 'collector.json') -Encoding UTF8
}
