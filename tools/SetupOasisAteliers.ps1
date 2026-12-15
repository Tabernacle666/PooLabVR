# OASIS Legacy - install permanent worktrees, never touch the old workspace.
param([string]$Root = 'D:\GITLINK')
$ErrorActionPreference = 'Stop'
$git = (Get-Command git -ErrorAction Stop).Source
function G {
    & $git @args
    if ($LASTEXITCODE -ne 0) { throw "Git failed ($LASTEXITCODE): $args" }
}
$repo = 'https://github.com/Tabernacle666/PooLabVR.git'
$teams = [ordered]@{
    'OASIS-INTEGRATION' = 'integration'
    'OASIS-MOTEUR' = 'team/moteur'
    'OASIS-CAPACITES' = 'team/capacites'
    'OASIS-NATURE' = 'team/nature'
    'OASIS-VEGETATION' = 'team/vegetation'
    'OASIS-OBJETS-1994' = 'team/objets-1994'
    'OASIS-VEHICULES' = 'team/vehicules'
    'OASIS-OUTILS' = 'team/outils'
    'OASIS-URBANISME' = 'team/urbanisme'
    'OASIS-LEVEL-DESIGN' = 'team/level-design'
    'OASIS-AUDIO' = 'team/audio'
    'OASIS-CULTURE-1994' = 'team/culture-1994'
    'OASIS-ERGO' = 'team/ergo'
    'OASIS-SOCIAL' = 'team/social'
}
if ((Test-Path -LiteralPath $Root) -and @(Get-ChildItem -LiteralPath $Root -Force).Count -gt 0) {
    throw "Root is not empty: $Root. No existing work has been changed."
}
New-Item -ItemType Directory -Path $Root -Force | Out-Null
$main = Join-Path $Root 'OASIS-CREATEUR'
G clone --filter=blob:none --no-checkout --single-branch --branch main --no-tags $repo $main
# Fetch only active branches (not historical laboratory or archive refs).
foreach ($branch in $teams.Values) {
    G -C $main config --add remote.origin.fetch "+refs/heads/${branch}:refs/remotes/origin/${branch}"
}
G -C $main fetch --no-tags origin
# Sparse checkout before materializing files. Only archived fabrication payloads omitted.
function Materialize([string]$path) {
    G -C $path sparse-checkout set --no-cone '/*' '!/patches/'
    # Safe only here: paths are newly created and have no user changes.
    G -C $path reset --hard HEAD
}
Materialize $main
foreach ($entry in $teams.GetEnumerator()) {
    $path = Join-Path $Root $entry.Key
    $branch = $entry.Value
    G -C $main worktree add --no-checkout -b $branch $path "origin/$branch"
    G -C $path branch --set-upstream-to="origin/$branch" $branch
    Materialize $path
}
G -C $main worktree list
Write-Host "Done. Add $main as a local repository in GitHub Desktop 3.6+."
Write-Host 'No old workspace was touched.'
