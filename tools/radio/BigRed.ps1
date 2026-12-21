# Run the original two-surface audio laboratory at its exact pre-GT revision.
# The old launcher requires a branch named team/audio. Use an independent local
# checkout with no network remote and never move a ref in the user's repository.
$ErrorActionPreference = 'Stop'
$source = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$pin = '44dec185709a4801f56831edd80c3b5ac916f5ea'
$lab = Join-Path (Split-Path $source -Parent) 'OASIS-BigRed-44dec185'
function Invoke-LabCommand([string]$program, [string[]]$arguments) {
    & $program @arguments
    if ($LASTEXITCODE -ne 0) {throw "$program ($LASTEXITCODE)"}
}
if (!(Test-Path -LiteralPath $lab)) {
    Invoke-LabCommand git @('-C',$source,'cat-file','-e',"$pin^{commit}")
    Invoke-LabCommand git @('init','-b','team/audio',$lab)
    Invoke-LabCommand git @('-C',$lab,'fetch','--no-tags','--depth=1',$source,$pin)
    Invoke-LabCommand git @('-C',$lab,'checkout','-b','team/audio','FETCH_HEAD')
}
Push-Location -LiteralPath $lab
try {
    if ((git rev-parse HEAD) -ne $pin -or (git branch --show-current) -ne 'team/audio') {
        throw "Revision du laboratoire inattendue dans $lab"
    }
    if (git status --porcelain --untracked-files=no) {throw 'Modifications locales dans le laboratoire.'}
    $bin = Join-Path $lab 'build\bin\Release'
    $exe = Join-Path $bin 'OASIS.exe'
    $record = Join-Path $bin 'OASIS.session-revision.json'
    if (!(Test-Path -LiteralPath $exe) -or !(Test-Path -LiteralPath $record)) {
        Invoke-LabCommand powershell.exe @('-NoProfile','-ExecutionPolicy','Bypass','-File','tools\Build.ps1','-Target','all')
        $hash = (Get-FileHash -Algorithm SHA256 -LiteralPath $exe).Hash
        @{revision=$pin;sha256=$hash} | ConvertTo-Json | Set-Content -LiteralPath $record -Encoding UTF8
    }
    Invoke-LabCommand cmd.exe @('/c','run.bat')
} finally {Pop-Location}
