# Managed derived data only. No profile, build, source, or historical cache migration.
function Enter-OasisCache([string]$Repo) {
    $managed = [string]::IsNullOrWhiteSpace($env:OASIS_BAKE_CACHE)
    if ($managed) {
        $common = (& git -C $Repo rev-parse --path-format=absolute --git-common-dir)
        if ($LASTEXITCODE -ne 0) { throw 'Cannot resolve common Git directory.' }
        $owner = Split-Path -Parent ([IO.Path]::GetFullPath($common.Trim()))
        if ((Split-Path -Leaf $owner) -ieq 'OASIS-CREATEUR') {
            $env:OASIS_BAKE_CACHE = Join-Path (Split-Path -Parent $owner) '_CACHE\session-bake'
        } else {
            $env:OASIS_BAKE_CACHE = Join-Path $Repo '.oasis-local\cache\session-bake'
        }
    }
    $root = [IO.Path]::GetFullPath($env:OASIS_BAKE_CACHE)
    $env:OASIS_BAKE_CACHE = $root
    New-Item -ItemType Directory -Force -Path $root | Out-Null
    # All launchers take a shared lease; maintenance must obtain an exclusive
    # lease. Two ateliers may run simultaneously without deleting live inputs.
    $leasePath = Join-Path $root '.oasis-cache.lock'
    $lease = $null
    $lastError = $null
    for ($i=0; $i -lt 100 -and $null -eq $lease; $i++) {
        try { $lease = [IO.File]::Open($leasePath,'OpenOrCreate','ReadWrite','ReadWrite') }
        catch [IO.IOException] {
            $lastError = $_.Exception.GetBaseException()
            $win32 = $lastError.HResult -band 0xffff
            # Only actual sharing/lock violations warrant a contention retry.
            if ($win32 -notin @(32,33)) {
                throw ("Cache lock open failed: {0} (0x{1:X8}): {2}" -f $leasePath,$lastError.HResult,$lastError.Message)
            }
            Start-Sleep -Milliseconds 100
        }
    }
    if ($null -eq $lease) {
        throw ("Cache lock contention: {0} (0x{1:X8}): {2}" -f $leasePath,$lastError.HResult,$lastError.Message)
    }
    Write-Host "[OASIS CACHE] $root (managed=$managed)"
    [pscustomobject]@{Lease=$lease;Managed=$managed;Started=[datetime]::UtcNow}
}
function Get-OasisCacheFiles([string]$Root) {
    # Refuse to follow reparse points. Only generated cache payloads are eligible.
    foreach ($entry in Get-ChildItem -LiteralPath $Root -Force) {
        if ($entry.Attributes -band [IO.FileAttributes]::ReparsePoint) { continue }
        if ($entry.PSIsContainer) { Get-OasisCacheFiles -Root $entry.FullName }
        elseif ($entry.Name -match '^[0-9a-f]{64}\.bin(?:\.recipes)?$' -or
                $entry.Name -match '^[0-9a-f]{62}\.bin$' -or
                $entry.Name -match '^[0-9a-f]{64}\.bin(?:\.recipes)?\.\d+\.\d+\.tmp$' -or
                $entry.Name -match '^[0-9a-f]{62}\.bin\.\d+\.\d+\.tmp$') { $entry }
    }
}
function Invoke-OasisCacheMaintenance([string]$Root,[datetime]$SessionStart) {
    $limit = 32
    if ($env:OASIS_CACHE_BUDGET_GIB) {
        $parsed=0
        if (![int]::TryParse($env:OASIS_CACHE_BUDGET_GIB,[ref]$parsed) -or $parsed -lt 1) {
            throw 'OASIS_CACHE_BUDGET_GIB must be a positive integer.'
        }
        $limit=$parsed
    }
    $budget = [long]$limit * 1GB
    $target = [long]($budget * 0.85)
    $lease = $null
    try { $lease = [IO.File]::Open((Join-Path $Root '.oasis-cache.lock'),'OpenOrCreate','ReadWrite','None') }
    catch [IO.IOException] { Write-Host '[OASIS CACHE] Another session active; maintenance deferred.'; return }
    try {
        $files = @(Get-OasisCacheFiles -Root $Root)
        $total = [long](($files | Measure-Object -Property Length -Sum).Sum)
        $before = $total
        $removed = 0
        # Interrupted temporary writes are never valid cache records.
        foreach ($entry in @($files | Where-Object {$_.Extension -eq '.tmp'})) {
            try { Remove-Item -LiteralPath $entry.FullName -Force -ErrorAction Stop; $total-=$entry.Length; $removed++ }
            catch { Write-Warning "Cannot remove cache temporary: $($entry.Name)" }
        }
        if ($total -gt $budget) {
            # Preserve the current session's complete working set, including
            # chunks touched by reads or deduplicated writes. A cold historical
            # manifest may miss if one of its chunks was evicted; normal rebuild
            # is the existing recovery path, never use invalid or partial data.
            $old = @($files | Where-Object {$_.Extension -ne '.tmp' -and $_.LastWriteTimeUtc -lt $SessionStart} |
                Sort-Object LastWriteTimeUtc)
            foreach ($entry in $old) {
                if ($total -le $target) { break }
                try { Remove-Item -LiteralPath $entry.FullName -Force -ErrorAction Stop; $total-=$entry.Length; $removed++ }
                catch { Write-Warning "Cannot remove cache entry: $($entry.Name)" }
            }
        }
        Write-Host ("[OASIS CACHE] {0:N2} -> {1:N2} GiB, {2} files removed; target {3} GiB." -f ($before/1GB),($total/1GB),$removed,$limit)
        if ($total -gt $budget) {
            Write-Warning 'Current working set exceeds cache target. Preserved to avoid perpetual rebuilding; historical entries were evicted.'
        }
    } finally { $lease.Dispose() }
}
