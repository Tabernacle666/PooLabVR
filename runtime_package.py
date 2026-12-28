"""Package a team's free-play entry point once. Never check out a playable SHA."""
import os
from pathlib import Path, PurePosixPath
import re
import subprocess

FLAGS = getattr(subprocess, 'CREATE_NO_WINDOW', 0)
NATIVE = {'team/torque': ('build/bin', ['strategie']),
          'team/vulkan': ('.', []), 'team/quest3s': ('.', [])}


class Inputs:
    """Read a build's inputs, even for pre-manifest games several Pulls behind."""
    def __init__(self, path, revision, historical):
        self.path, self.revision, self.historical = path, revision, historical
        self.root = path / 'build' / 'session' / revision
        self.tools = self.root / 'tools'

    def git(self, *args):
        p = subprocess.run(['git', *args], cwd=self.path, stdout=subprocess.PIPE,
                           stderr=subprocess.PIPE, creationflags=FLAGS,
                           env=dict(os.environ, GIT_TERMINAL_PROMPT='0', GCM_INTERACTIVE='Never'))
        if p.returncode:
            raise RuntimeError(f"Ressources {self.revision[:8]} · {p.stderr.decode('utf8','replace')}")
        return p.stdout

    def read(self, name):
        if self.historical:
            return self.git('cat-file','blob',self.revision+':'+name)
        return (self.path / name).read_bytes()

    def save(self, name, data=None):
        file = self.root / name
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_bytes(self.read(name) if data is None else data)
        return file

    def social(self, release):
        # Use the exact worker and lifecycle code shipped with this Lara.
        runner = 'tools/social/RunSocial.ps1'
        script = self.read(runner).decode('utf-8-sig')
        parts = set(re.findall(r"art/social/[\w.-]+", script))
        if not parts:
            raise RuntimeError('Modèle Lara non identifié')
        for name in parts:
            self.save(name)
        for name in ('SetupSocial.ps1','social_agent.py','Speak.ps1','andre_bouchard.txt','textile22.py'):
            if name in script or name in ('Speak.ps1','andre_bouchard.txt'):
                self.save('tools/social/'+name)
        # Keep diagnostics and persistent Python installations in the real team's local folder.
        # Only immutable inputs move. The geometry is already packaged by CMake.
        script = script.replace("Join-Path $Repo 'art/social/", "Join-Path $env:SESSION_DATA 'art/social/")
        script = re.sub(r"Join-Path \$Repo 'assets[/\\]packs[/\\]", "Join-Path $Bin 'packs/", script)
        if not (release / 'packs/oasis_mg2_v1/geometry').is_dir():
            raise RuntimeError('Géométrie sociale absente du jeu compilé')
        self.save(runner, script.encode('utf-8-sig'))

    def configure(self, social, indexed=False):
        # Let cmd evaluate the team's real no-argument defaults (including labels,
        # clears, conditional defaults and future switches). Only redirect the handoff.
        batch = self.read('run.bat')
        handoff = b'"%~dp0tools\\LaunchSession.ps1"'
        if batch.count(handoff) != 1:
            raise RuntimeError("Point d'entrée de run.bat inconnu")
        # Git blobs can contain LF only. cmd's label jumps require DOS line endings.
        batch = batch.replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')
        self.save('configure.cmd', batch.replace(handoff,b'"%SESSION_ADAPTER%"'))
        self.save('tools/CacheSession.ps1')
        if not (self.historical or social):
            return self.path / 'tools/LaunchSession.ps1'
        self.save('tools/LaunchSession.ps1')
        # A social session owns live workers. Do not install or launch them at build time.
        # Historical games also must not run checkout preflight or restage the current MG2.
        source = self.read('tools/RunSession.ps1').decode('utf-8-sig')
        param = source.splitlines()[0]
        marker = re.search(r"^    if .*\$env:OASIS_SOURCE_DIRTY -ne '0'.*$",source,re.M)
        if not param.startswith('param(') or not marker:
            raise RuntimeError('Version de RunSession non reconnue')
        prepare = source[marker.end():]
        lead = """
$repo = $env:SESSION_REPO
$bin = Split-Path -Parent $env:SESSION_BINARY
$exe = $env:SESSION_BINARY
$branch = $env:SESSION_BRANCH
$checkoutRevision = $env:OASIS_SOURCE_REVISION
$ErrorActionPreference = 'Stop'
try {
"""
        if social or indexed:
            boundary = "if ($Mode -eq 'social') {" if social else "if ($Mode -in @('target','beta')) {"
            prepare, sep, _ = prepare.partition(boundary)
            if not sep:
                raise RuntimeError('Session absente de cette compilation')
            prepare += """
    Start-Process -FilePath $exe -WorkingDirectory $bin -ArgumentList @('--interactive') -Wait -PassThru | Out-Null
    exit 0
} finally { if ($cacheLease) { $cacheLease.Dispose() } }
"""
        else:
            self.historical_models(source)
            prepare = prepare.replace("Join-Path $repo 'assets\\buildings\\", "Join-Path $bin 'buildings\\")
        self.save('tools/RunSession.ps1',(param+lead+prepare).encode('utf-8-sig'))
        return self.tools / 'LaunchSession.ps1'

    def historical_models(self, source):
        # The old extractor still handles rigs, poses, print recipes and glTF dependencies.
        # Its input is the compiled Git tree, never a guess based on a directory timestamp.
        vehicle = self.read('tools/StageVehicle.ps1')
        # Hash and reuse each existing model in the team's content-addressed cache.
        # Keep the archive provider independent of the current checkout and index.
        start = vehicle.index(b'$tracked = @(& git ')
        end = vehicle.index(b'$hashSource = ',start)
        provider = b"""$archive = & py -3 (Join-Path $PSScriptRoot 'MaterializeRuntimePackage.py') $repo $relative $cache
if ($LASTEXITCODE -ne 0 -or !$archive) { throw "Cannot restore runtime package: $relative" }
$archive = $archive.Trim()
"""
        vehicle = vehicle[:start]+provider+vehicle[end:]
        self.save('tools/StageVehicle.ps1',vehicle.replace(
            b"Join-Path $repo 'build\\vehicle-lab'",b"Join-Path $env:SESSION_REPO 'build\\vehicle-lab'"))
        self.save('tools/MaterializeRuntimePackage.py', Path(__file__).read_bytes())
        if 'StageAtelier.py' in source:
            self.save('tools/StageAtelier.py')
        for script in ('ComposeBookPrint.ps1','StageBookIllustrations.py','StageF190.py','Gt94Seats.py'):
            if script.encode() in vehicle:
                self.save('tools/'+script)


def materialize(repo, relative, cache):
    """Legacy asset provider called by StageVehicle and StageAtelier, once per migration."""
    revision = os.environ['OASIS_SOURCE_REVISION']
    inputs = Inputs(Path(os.environ['SESSION_REPO']), revision, True)
    relative = PurePosixPath(relative).as_posix()
    records = inputs.git('ls-tree','-rz',revision,'--',relative)
    if not records:
        raise RuntimeError('Ressource absente de '+revision+': '+relative)
    # Read directly from the working folder only if the exact single-file blob
    # is still present. No later launch depends on this input archive.
    if records.count(b'\0') == 1 and (inputs.path/relative).is_file():
        oid = records.split(b'\t',1)[0].split()[-1]
        if inputs.git('hash-object','--no-filters','--',relative).strip() == oid:
            return inputs.path/relative
    for item in records.rstrip(b'\0').split(b'\0'):
        attrs, raw = item.split(b'\t',1)
        mode, kind, oid = attrs.split()
        name = raw.decode('utf8')
        if (kind != b'blob' or mode not in (b'100644', b'100755') or
                not (name == relative or name.startswith(relative+'/')) or
                Path(name).is_absolute() or '..' in Path(name).parts or ':' in name or '\\' in name):
            raise ValueError(name)
        target = inputs.root / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(inputs.git('cat-file','blob',oid.decode()))
    return inputs.root / relative


if __name__ == '__main__':
    import sys
    print(materialize(*sys.argv[1:]))
