"""OASIS worktrees. No window calls here. All operations run on workers."""
from dataclasses import dataclass
import hashlib
import json
import os
from pathlib import Path
import py_compile
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parent
MAIN = 'main'
FLAT = 'team/multiplayer'
LAUNCHER_REF = '+refs/heads/integration:refs/remotes/origin/integration'
ENV = dict(os.environ, GIT_TERMINAL_PROMPT='0', GCM_INTERACTIVE='Never')
FLAGS = getattr(subprocess, 'CREATE_NO_WINDOW', 0)
VALID = re.compile(r'main|team/[a-z0-9][a-z0-9-]*')


def git(folder, *args):
    result = subprocess.run(['git', *args], cwd=folder, env=ENV, creationflags=FLAGS,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                            encoding='utf-8', errors='replace', timeout=600)
    if result.returncode:
        raise RuntimeError(result.stderr.strip() or 'Git ' + args[0])
    return result.stdout.strip()


def check(folder, branch):
    if git(folder, 'branch', '--show-current') != branch:
        raise RuntimeError(f'{folder} ne contient pas {branch}')
    if git(folder, 'status', '--porcelain', '-uno'):
        raise RuntimeError(f'Modifications locales dans {folder}')


def prepare_packaging():
    """Seed an editable atelier outside Git; preserve every existing file."""
    source = ROOT / 'packaging' / '90s-simulator'
    files = (sorted(source.glob('*.svg')) + [source / 'LISEZ-MOI.md']
             + sorted((source / 'photos').glob('*.jpg'))
             + sorted(source.glob('apercu-*.jpg')))
    if len(files) < 2 or not all(path.is_file() for path in files):
        raise RuntimeError('Les sources 90\'s simulator manquent · actualiser le lanceur.')
    destination = ROOT.parent / '90s-simulator-assets' / 'edition-photographique'
    destination.mkdir(parents=True, exist_ok=True)
    for path in files:
        target = destination / path.relative_to(source)
        target.parent.mkdir(parents=True, exist_ok=True)
        # Exclusive creation makes repeated clicks and simultaneous launchers safe.
        try:
            with path.open('rb') as original, target.open('xb') as local:
                shutil.copyfileobj(original, local)
        except FileExistsError:
            continue
    return destination


def launcher_lag():
    return int(git(ROOT, 'rev-list', '--count', 'HEAD..refs/remotes/origin/integration'))


def update_launcher(progress):
    check(ROOT, 'integration')
    git(ROOT, 'fetch', '--no-tags', '--no-write-fetch-head', '--refmap=', 'origin', LAUNCHER_REF)
    target = git(ROOT, 'rev-parse', 'refs/remotes/origin/integration')
    if git(ROOT, 'rev-list', '--count', target + '..HEAD') != '0':
        raise RuntimeError('Commits locaux sur integration, mise à jour annulée.')

    # Validate the fetched Python sources before replacing the working launcher.
    progress('Compile')
    with tempfile.TemporaryDirectory(prefix='OASIS-') as tmp:
        archive = Path(tmp) / 'launcher.zip'
        git(ROOT, 'archive', '--format=zip', '--output=' + str(archive), target, '--', '*.py')
        with zipfile.ZipFile(archive) as source:
            source.extractall(tmp)
        result = subprocess.run([sys.executable, '-E', '-c', 'import launcher, workshops'],
                                cwd=tmp, creationflags=FLAGS, capture_output=True, timeout=30)
        if result.returncode:
            raise RuntimeError(result.stderr.decode(errors='replace').strip() or 'Compilation impossible')
    check(ROOT, 'integration')
    git(ROOT, 'merge', '--ff-only', target)
    if git(ROOT, 'rev-parse', 'HEAD') != target:
        raise RuntimeError('La révision du lanceur a changé.')
    for name in ('launcher.py', 'workshops.py', 'quest_usb.py'):
        if not (ROOT / name).is_file():
            continue
        py_compile.compile(str(ROOT / name), doraise=True,
                           invalidation_mode=py_compile.PycInvalidationMode.CHECKED_HASH)


def catalog():
    # Some installations only track main and a fixed list of old workshops.
    git(ROOT, 'fetch', '--no-tags', '--no-write-fetch-head', '--prune', '--refmap=',
        'origin', '+refs/heads/main:refs/remotes/origin/main',
        '+refs/heads/team/*:refs/remotes/origin/team/*', LAUNCHER_REF)
    paths = {}
    for line in git(ROOT, 'worktree', 'list', '--porcelain', '-z').split('\0'):
        if line.startswith('worktree '):
            folder = Path(line[9:])
        elif line.startswith('branch refs/heads/'):
            branch = line.removeprefix('branch refs/heads/')
            if VALID.fullmatch(branch):
                paths[branch] = folder
    # Include independent clones and worktrees with nonstandard directory names.
    for folder in ROOT.parent.glob('OASIS-*'):
        if (folder / '.git').exists() and folder not in paths.values() and folder != ROOT:
            try:
                paths.setdefault(git(folder, 'branch', '--show-current'), folder)
            except RuntimeError:
                continue
    refs = git(ROOT, 'for-each-ref', '--format=%(refname:strip=3) %(objectname)',
               'refs/remotes/origin/main', 'refs/remotes/origin/team/')
    result = {}
    for line in refs.splitlines():
        branch, revision = line.split()
        if VALID.fullmatch(branch):
            result[branch] = (paths.get(branch, ROOT.parent / ('OASIS-' + branch.removeprefix('team/').upper())), revision)
    return result


@dataclass(frozen=True)
class State:
    path: Path
    target: str
    behind: int | None
    action: str
    error: str = ''
    head: str = ''
    next_commit: str = ''


def binary(path):
    return path / 'build/bin/Release/OASIS.exe'


def digest(exe):
    h = hashlib.sha256()
    with exe.open('rb') as f:
        for chunk in iter(lambda: f.read(1048576), b''):
            h.update(chunk)
    return h.hexdigest()


def identity(path):
    return binary(path).with_name('OASIS.session-revision.json')


# Cache only for the dashboard. execute() always verifies the actual bytes.
_scan_hashes = {}


def scan_digest(exe):
    info = exe.stat()
    signature = (info.st_ino, info.st_size, info.st_mtime_ns, info.st_ctime_ns)
    previous = _scan_hashes.get(exe)
    if previous and previous[0] == signature:
        return previous[1]
    value = digest(exe)
    _scan_hashes[exe] = (signature, value)
    return value


def ready(path, head, *, scanning=False):
    try:
        meta = json.loads(identity(path).read_text('utf-8-sig'))
        return meta['revision'] == head and meta['sha256'].lower() == (scan_digest if scanning else digest)(binary(path))
    except (OSError, KeyError, ValueError, TypeError, AttributeError):
        return False


def inspect(branch, path, target):
    if not path.exists():
        return State(path, target, None, 'Installer')
    if not (path / '.git').exists():
        raise RuntimeError(f'Dossier occupé ou absent du dépôt · {path}')
    check(path, branch)
    if git(path, 'remote', 'get-url', 'origin') != git(ROOT, 'remote', 'get-url', 'origin'):
        raise RuntimeError(f'Origine différente · {path}')
    head = git(path, 'rev-parse', 'HEAD')
    action = 'Jouer' if ready(path, head, scanning=True) else 'Compiler'
    if head == target:
        return State(path, target, 0, action, head=head)
    try:
        git(path, 'cat-file', '-e', target + '^{commit}')
    except RuntimeError:
        git(path, 'fetch', '--no-tags', '--no-write-fetch-head', 'origin', 'refs/heads/' + branch)
    # Count playable steps, keeping a merge and its side history together.
    span = head + '..' + target
    rows = git(path, 'rev-list', '--ancestry-path', '--parents', span).splitlines()
    parents = {}
    for row in rows:
        commit, *links = row.split()
        parents[commit] = links
    if target not in parents:
        return State(path, target, None, 'Bloqué', f'Historique divergent · {path}')
    steps = []
    current = target
    while current != head:
        steps.append(current)
        current = next(p for p in parents[current] if p == head or p in parents)
    return State(path, target, len(steps), action, head=head, next_commit=steps[-1])


def advance(branch, state):
    path = state.path
    target = state.next_commit
    if state.action == 'Installer':
        local = git(ROOT, 'branch', '--list', '--format=%(refname:short)', branch)
        if local:
            git(ROOT, 'worktree', 'add', str(path), branch)
        else:
            git(ROOT, 'worktree', 'add', '-b', branch, str(path), 'origin/' + branch)
        return
    validate(branch, state)
    if not target or target == state.head:
        raise RuntimeError('Aucun commit à tirer')
    # The fetch was done during discovery. Only advance to that exact revision.
    git(path, 'merge', '--ff-only', target)
    if git(path, 'rev-parse', 'HEAD') != target:
        raise RuntimeError(f'Révision locale différente · {path}')


def validate(branch, state):
    check(state.path, branch)
    if git(state.path, 'rev-parse', 'HEAD') != state.head:
        raise RuntimeError('Révision modifiée, actualiser les équipes')


def stamp(path):
    try:
        return path.stat().st_mtime_ns
    except OSError:
        return None


def flat_tail(path):
    # The last messages also include the actual engine failure, when available.
    try:
        with path.open('rb') as src:
            src.seek(max(0, src.seek(0, 2) - 32768))
            return src.read().decode('utf-8-sig', errors='replace').splitlines()
    except OSError:
        return []


def run_flat(command, options, path, log, progress):
    journal = path / '.oasis-local' / 'basalt-latest.log'
    previous = last = stamp(journal)
    presented = False
    window = None
    with log.open('wb') as out:
        with subprocess.Popen(command, stdout=out, **options) as game:
            while not presented:
                try:
                    game.wait(timeout=0.25)
                except subprocess.TimeoutExpired:
                    pass
                # A previous run's journal survives until staging succeeds.
                current = stamp(journal)
                if current is not None and last != current:
                    lines = flat_tail(journal)
                    if lines:
                        last = current
                    for line in lines:
                        match = re.match(r'coop window=(\d+) ', line)
                        if match and window != int(match[1]):
                            window = int(match[1])
                            if progress and game.returncode is None:
                                progress(('Chargement…', window))
                        if line.startswith(('coop first_frame=presented', 'coop bootstrap=complete', 'coop fps=')):
                            presented = True
                if game.returncode is not None:
                    break
            if presented and progress and game.returncode is None:
                progress(('En jeu', None))
            code = game.wait()
    lines = flat_tail(journal) if stamp(journal) != previous else []
    with log.open('ab') as out:
        out.write(f'\n[OASIS] run.bat exit={code} (0x{code & 0xffffffff:08X})\n'.encode())
        if lines:
            out.write(('\n'.join(lines[-32:]) + '\n').encode('utf-8'))
    if code or not presented:
        reason = f'Échec 0x{code & 0xffffffff:08X}' if code else 'Fin avant la première image'
        detail = next((s for s in reversed(lines) if s.startswith(('coop startup=', 'erreur='))), '')
        raise RuntimeError(f'{reason}\n{detail}\n{log}')


def execute(branch, state, playing, choice=None, progress=None):
    validate(branch, state)
    path = state.path
    env = ENV.copy()
    for key in ('OASIS_COOP', 'OASIS_NEW_MATCH', 'OASIS_FLAT_CHOICE'):
        env.pop(key, None)
    if playing:
        if not ready(path, state.head):
            raise RuntimeError('Exécutable à recompiler')
        if branch == FLAT:
            env['OASIS_FLAT_CHOICE'] = str(choice)
        script = 'run.bat'
    else:
        script = 'build.bat'
        identity(path).unlink(missing_ok=True)
    log = ROOT / '.oasis-local' / (branch.removeprefix('team/') + '-' + script + '.log')
    log.parent.mkdir(exist_ok=True)
    command = [os.environ.get('COMSPEC', 'cmd.exe'), '/d', '/c', script]
    options = dict(cwd=path, env=env, stderr=subprocess.STDOUT, creationflags=FLAGS)
    if playing and branch == FLAT:
        return run_flat(command, options, path, log, progress)
    with log.open('wb') as out:
        result = subprocess.run(command, stdout=out, **options)
    if result.returncode:
        raise RuntimeError(f"Échec {result.returncode} · {log}")
    if not playing:
        validate(branch, state)
        # Same identity contract as RunSession.ps1 -Build, without starting a game.
        meta = dict(revision=state.head, sha256=digest(binary(path)))
        with tempfile.NamedTemporaryFile('w', dir=binary(path).parent, delete=False) as f:
            json.dump(meta, f)
        os.replace(f.name, identity(path))


def fairlady_cmake():
    """Also support the CMake bundled with Visual Studio on a normal desktop PATH."""
    import shutil
    command = shutil.which('cmake')
    if command:
        return command
    vswhere = Path(os.environ.get('ProgramFiles(x86)', r'C:\Program Files (x86)')) / 'Microsoft Visual Studio/Installer/vswhere.exe'
    if vswhere.is_file():
        result = subprocess.run([str(vswhere), '-latest', '-products', '*', '-utf8',
                                 '-find', r'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'],
                                capture_output=True, encoding='utf-8', creationflags=FLAGS)
        if result.stdout.strip():
            return result.stdout.strip().splitlines()[0]
    raise RuntimeError('Fairlady requiert CMake et les outils C++ de Visual Studio.')


def run_fairlady(progress):
    source = ROOT / 'fairlady'
    build = ROOT / '.oasis-local' / 'fairlady'
    build.mkdir(parents=True, exist_ok=True)
    exe = build / 'Release' / 'FairladyLab.exe'
    log = build / 'fairlady.log'
    stamp_file = build / 'sources.sha256'
    fingerprint = hashlib.sha256()
    for path in sorted(source.rglob('*')):
        if path.is_file() and not {'build', 'assets'}.intersection(path.relative_to(source).parts):
            fingerprint.update(path.relative_to(source).as_posix().encode('utf-8'))
            fingerprint.update(digest(path).encode('ascii'))
    revision = fingerprint.hexdigest()
    with log.open('wb') as output:
        def run(args):
            result = subprocess.run(args, cwd=build, stdout=output, stderr=subprocess.STDOUT,
                                    creationflags=FLAGS)
            if result.returncode:
                output.flush()
                report = log.read_bytes().decode('utf-8', 'replace')
                # MSBuild often ends with a long chain of notes about overloads.
                errors = [line.strip() for line in report.splitlines()
                          if re.search(r'\b(?:error|erreur)\b', line, re.I)]
                detail = '\n'.join(errors[:5])[:1050] if errors else report[-1050:]
                raise RuntimeError(f'Fairlady · code {result.returncode}\n{detail}\n{log}')
        if not (exe.is_file() and stamp_file.is_file() and
                stamp_file.read_text().strip() == revision):
            progress('Compilation…')
            cmake = fairlady_cmake()
            stamp_file.unlink(missing_ok=True)
            run([cmake, '-S', str(source), '-B', str(build), '-A', 'x64'])
            run([cmake, '--build', str(build), '--config', 'Release', '--target', 'FairladyLab', '--parallel'])
            if not exe.is_file():
                raise RuntimeError(f'Exécutable Fairlady absent. Journal {log}')
            stamp_file.write_text(revision)
        progress('Ouvert')
        run([str(exe), '--windowed'])
