# One-click setup: install only signed NVIDIA MSI, no driver/TDR changes.
param([string]$Mode='lod',[switch]$NoBuild)
$ErrorActionPreference='Stop'
$repo=Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $repo
try {
    $branch=(& git branch --show-current).Trim()
    if ($LASTEXITCODE -ne 0 -or $branch -notmatch '^(main|integration|team/[a-z0-9-]+)
    # Pull is done before dot sourcing the latest helper; RunSession also verifies revision.
    if (!$NoBuild) {
        $env:GIT_TERMINAL_PROMPT = '0'
        $env:GCM_INTERACTIVE = 'Never'
        & git pull --ff-only origin $branch
        if ($LASTEXITCODE -ne 0) {throw 'Pull fast-forward refuse ; aucun reset effectue.'}
    }
    . (Join-Path $PSScriptRoot 'NsightSession.ps1')
    $cache=Join-Path $repo '.oasis-local\nsight-install'
    New-Item -ItemType Directory -Force -Path $cache | Out-Null
    function Install-NvidiaMsi([string]$Url,[string]$Name) {
        $msi=Join-Path $cache ($Name+'.msi')
        $log=Join-Path $cache ($Name+'.install.log')
        if (!(Test-Path -LiteralPath $msi)) {
            Write-Host "Telechargement NVIDIA : $Name"
            [Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12
            $part=$msi+'.part'
            Invoke-WebRequest -UseBasicParsing -Uri $Url -OutFile $part
            Move-Item -LiteralPath $part -Destination $msi -Force
        }
        $sig=Get-AuthenticodeSignature -FilePath $msi
        if ($sig.Status -ne 'Valid' -or !$sig.SignerCertificate -or $sig.SignerCertificate.Subject -notmatch '(?i)NVIDIA Corporation') {
            throw "Signature NVIDIA invalide : $Name ($($sig.Status)). Aucun installateur execute."
        }
        Write-Host "Installation NVIDIA : $Name"
        $p=Start-Process -FilePath "$env:SystemRoot\System32\msiexec.exe" -ArgumentList @('/i',('"'+$msi+'"'),'/quiet','/norestart','/L*v',('"'+$log+'"')) -Verb RunAs -Wait -PassThru
        if ($p.ExitCode -eq 3010) {throw "Installation terminee ; Windows demande un redemarrage. Relancer nsight.bat apres celui-ci."}
        if ($p.ExitCode -ne 0) {throw "MSI $Name : code $($p.ExitCode). Journal : $log"}
    }
    try {$nsys=Find-OasisNsys} catch {
        if ($env:OASIS_NSYS_EXE) {throw}
        Write-Host $_.Exception.Message
        Install-NvidiaMsi 'https://developer.nvidia.com/downloads/assets/tools/secure/nsight-systems/2026_6/nsightsystems-2026.6.1.251-39333969.msi' 'NsightSystems-2026.6.1'
        $nsys=Find-OasisNsys
    }
    $env:OASIS_NSYS_EXE=$nsys
    # Keep OASIS on the ordinary desktop token. Only the independent collector requests elevation.
    $runner=@('-NoProfile','-ExecutionPolicy','Bypass','-File',(Join-Path $PSScriptRoot 'RunSession.ps1'),'-Mode',$Mode,'-Nsight','-Auto')
    if (!$NoBuild) {$runner+='-Build'}
    & powershell.exe @runner
    $runCode=$LASTEXITCODE
    # Graphics is not needed for the Systems capture. No automatic download.
    exit $runCode
} catch {
    Write-Host "[OASIS NSIGHT] $($_.Exception.Message)"
    exit 1
}
) {throw 'Branche OASIS active requise.'}
    # Pull is done before dot sourcing the latest helper; RunSession also verifies revision.
    if (!$NoBuild) {
        $env:GIT_TERMINAL_PROMPT = '0'
        $env:GCM_INTERACTIVE = 'Never'
        & git pull --ff-only origin main
        if ($LASTEXITCODE -ne 0) {throw 'Pull fast-forward refuse ; aucun reset effectue.'}
    }
    . (Join-Path $PSScriptRoot 'NsightSession.ps1')
    $cache=Join-Path $repo '.oasis-local\nsight-install'
    New-Item -ItemType Directory -Force -Path $cache | Out-Null
    function Install-NvidiaMsi([string]$Url,[string]$Name) {
        $msi=Join-Path $cache ($Name+'.msi')
        $log=Join-Path $cache ($Name+'.install.log')
        if (!(Test-Path -LiteralPath $msi)) {
            Write-Host "Telechargement NVIDIA : $Name"
            [Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12
            $part=$msi+'.part'
            Invoke-WebRequest -UseBasicParsing -Uri $Url -OutFile $part
            Move-Item -LiteralPath $part -Destination $msi -Force
        }
        $sig=Get-AuthenticodeSignature -FilePath $msi
        if ($sig.Status -ne 'Valid' -or !$sig.SignerCertificate -or $sig.SignerCertificate.Subject -notmatch '(?i)NVIDIA Corporation') {
            throw "Signature NVIDIA invalide : $Name ($($sig.Status)). Aucun installateur execute."
        }
        Write-Host "Installation NVIDIA : $Name"
        $p=Start-Process -FilePath "$env:SystemRoot\System32\msiexec.exe" -ArgumentList @('/i',('"'+$msi+'"'),'/quiet','/norestart','/L*v',('"'+$log+'"')) -Verb RunAs -Wait -PassThru
        if ($p.ExitCode -eq 3010) {throw "Installation terminee ; Windows demande un redemarrage. Relancer nsight.bat apres celui-ci."}
        if ($p.ExitCode -ne 0) {throw "MSI $Name : code $($p.ExitCode). Journal : $log"}
    }
    try {$nsys=Find-OasisNsys} catch {
        if ($env:OASIS_NSYS_EXE) {throw}
        Write-Host $_.Exception.Message
        Install-NvidiaMsi 'https://developer.nvidia.com/downloads/assets/tools/secure/nsight-systems/2026_6/nsightsystems-2026.6.1.251-39333969.msi' 'NsightSystems-2026.6.1'
        $nsys=Find-OasisNsys
    }
    $env:OASIS_NSYS_EXE=$nsys
    # Keep OASIS on the ordinary desktop token. Only the independent collector requests elevation.
    $runner=@('-NoProfile','-ExecutionPolicy','Bypass','-File',(Join-Path $PSScriptRoot 'RunSession.ps1'),'-Mode',$Mode,'-Nsight','-Auto')
    if (!$NoBuild) {$runner+='-Build'}
    & powershell.exe @runner
    $runCode=$LASTEXITCODE
    # Graphics is not needed for the Systems capture. No automatic download.
    exit $runCode
} catch {
    Write-Host "[OASIS NSIGHT] $($_.Exception.Message)"
    exit 1
}
