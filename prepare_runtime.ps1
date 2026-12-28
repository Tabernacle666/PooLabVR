# Capture the exact launch boundary. The parent supplies only session inputs,
# never the user's unrelated OASIS_* environment.
$ErrorActionPreference = 'Stop'
function Start-Process {
    param([string]$FilePath, [string]$WorkingDirectory, [string[]]$ArgumentList,
          [switch]$Wait, [switch]$PassThru, [string]$WindowStyle)
    if ($FilePath -ne $env:SESSION_BINARY -or !$Wait -or !$PassThru) {
        throw "Unexpected launch during resource staging: $FilePath"
    }
    $runtime = @{}
    foreach ($item in Get-ChildItem Env:OASIS_*) {
        if ($item.Name -notmatch '^OASIS_(LAUNCH_.*|FLAT_CHOICE|NEW_MATCH)$') {
            $runtime[$item.Name] = $item.Value
        }
    }
    $record = @{
        runtime = $runtime
        args = @($ArgumentList)
        cwd = $WorkingDirectory
        managed = [bool]$managedCache
    }
    $record | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $env:SESSION_OUTPUT -Encoding UTF8
    [pscustomobject]@{ ExitCode=0; Id=$PID }
}
& $env:SESSION_ENTRY
exit $LASTEXITCODE
