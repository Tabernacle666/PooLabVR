param([Parameter(Mandatory=$true)][string]$Root)
$ErrorActionPreference='Stop'
New-Item -ItemType Directory -Force -Path $Root | Out-Null
function Get-LocalDownload([string]$Url,[string]$Path) {
    if (Test-Path -LiteralPath $Path) {return}
    Write-Host "SOCIAL : téléchargement $(Split-Path $Path -Leaf)"
    $partial="$Path.part"
    try {
        Invoke-WebRequest -Uri $Url -OutFile $partial -UseBasicParsing
        Move-Item -LiteralPath $partial -Destination $Path -Force
    } finally {if(Test-Path -LiteralPath $partial){Remove-Item -LiteralPath $partial -Force}}
}
function Install-Release([string]$Project,[string]$Pattern,[string]$Folder,[string]$Binary) {
    $dest=Join-Path $Root $Folder
    if ((Test-Path $dest) -and (Get-ChildItem $dest -Filter $Binary -Recurse -File | Select-Object -First 1)) {return}
    $headers=@{'User-Agent'='OASIS-SOCIAL'}
    $releases=Invoke-RestMethod -Uri "https://api.github.com/repos/$Project/releases?per_page=15" -Headers $headers
    $release=$null;$asset=$null
    foreach($candidate in $releases) {
        if ($candidate.draft) {continue}
        $asset=$candidate.assets | Where-Object {$_.name -match $Pattern} | Select-Object -First 1
        if ($asset) {$release=$candidate;break}
    }
    if (!$asset) {throw "Archive CPU x64 introuvable : $Project"}
    $zip=Join-Path $Root $asset.name
    Get-LocalDownload $asset.browser_download_url $zip
    $hash=(Get-FileHash -Algorithm SHA256 -LiteralPath $zip).Hash.ToLowerInvariant()
    if ($asset.digest -and $asset.digest -ne "sha256:$hash") {throw "Empreinte invalide : $zip"}
    # Windows PowerShell 5.1: avoid the host's Expand-Archive cmdlet/parameter binding.
    # Extract into a fresh sibling directory and publish only a complete installation.
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $stage="$dest.extract-$([Guid]::NewGuid().ToString('N'))"
    try {
        [System.IO.Compression.ZipFile]::ExtractToDirectory($zip,$stage)
        if (!(Get-ChildItem $stage -Filter $Binary -Recurse -File | Select-Object -First 1)) {throw "Binaire absent : $Binary"}
        if (Test-Path -LiteralPath $dest) {Remove-Item -LiteralPath $dest -Recurse -Force}
        Move-Item -LiteralPath $stage -Destination $dest
    } finally {
        if (Test-Path -LiteralPath $stage) {Remove-Item -LiteralPath $stage -Recurse -Force}
    }
    "$Project $($release.tag_name) $($asset.name) sha256:$hash" | Add-Content (Join-Path $Root 'versions.txt')
    Remove-Item -LiteralPath $zip -Force
}
Install-Release 'ggml-org/llama.cpp' 'bin-win-cpu-x64\.zip$' 'llama' 'llama-server.exe'
Install-Release 'ggml-org/whisper.cpp' '^whisper-bin-(win-)?x64\.zip$' 'whisper' 'whisper-cli.exe'
Get-LocalDownload 'https://huggingface.co/ggml-org/Qwen3-1.7B-GGUF/resolve/main/Qwen3-1.7B-Q4_K_M.gguf' (Join-Path $Root 'Qwen3-1.7B-Q4_K_M.gguf')
Get-LocalDownload 'https://huggingface.co/ggerganov/whisper.cpp/resolve/fb5ed9369c26eaf08392504d8446da431e0fffb9/ggml-base.bin' (Join-Path $Root 'ggml-base.bin')
$venv=Join-Path $Root 'venv'
$python=Join-Path $venv 'Scripts\python.exe'
if (!(Test-Path $python)) {
    if (Get-Command py.exe -ErrorAction SilentlyContinue) {& py.exe -3 -m venv $venv}
    else {& python.exe -m venv $venv}
    if ($LASTEXITCODE -ne 0) {throw 'Python venv indisponible'}
}
& $python -c 'import sounddevice' 2>$null
if ($LASTEXITCODE -ne 0) {
    & $python -m pip install --disable-pip-version-check 'sounddevice==0.5.3'
    if ($LASTEXITCODE -ne 0) {throw 'Installation PortAudio/sounddevice impossible'}
}
