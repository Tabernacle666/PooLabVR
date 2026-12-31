"""OASIS worktrees. No window calls here. All operations run on workers."""
from dataclasses import dataclass
from contextlib import contextmanager
from datetime import datetime, timezone
from runtime_package import Inputs, NATIVE
from functools import lru_cache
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
    for name in ('launcher.py', 'workshops.py', 'quest_usb.py', 'runtime_package.py'):
        if not (ROOT / name).is_file():
            continue
        py_compile.compile(str(ROOT / name), doraise=True,
                           invalidation_mode=py_compile.PycInvalidationMode.CHECKED_HASH)


def sync_refs():
    # One network operation for all teams. Do not run maintenance on UI refresh.
    git(ROOT, 'fetch', '--no-auto-maintenance', '--no-tags', '--no-write-fetch-head',
        '--prune', '--refmap=', 'origin', '+refs/heads/main:refs/remotes/origin/main',
        '+refs/heads/team/*:refs/remotes/origin/team/*', LAUNCHER_REF)


def remote_refs():
    lines = git(ROOT, 'for-each-ref', '--format=%(refname:strip=3) %(objectname)',
                'refs/remotes/origin/main', 'refs/remotes/origin/team/')
    return {k:v for k,v in (line.split() for line in lines.splitlines()) if VALID.fullmatch(k)}


@lru_cache(maxsize=1)
def sibling_repos(parent, directory_stamp):
    # Only re-enumerate siblings when the parent directory changes.
    with os.scandir(parent) as entries:
        return tuple(Path(e.path) for e in entries
                     if e.name[:6].upper() == 'OASIS-' and e.is_dir()
                     and os.path.exists(os.path.join(e.path, '.git')) and Path(e.path) != ROOT)


def local_heads():
    paths = {}
    for line in git(ROOT, 'worktree', 'list', '--porcelain', '-z').split('\0'):
        if line.startswith('worktree '):
            folder = Path(line[9:])
            head = ''
        elif line.startswith('HEAD '):
            head = line[5:]
        elif line.startswith('branch refs/heads/'):
            branch = line.removeprefix('branch refs/heads/')
            if VALID.fullmatch(branch):
                paths[branch] = folder, head
    known = {path for path, _ in paths.values()}
    for folder in sibling_repos(ROOT.parent, stamp(ROOT.parent)):
        if folder in known:
            continue
        # Independent clones normally have loose refs. Let Git handle packed
        # refs, linked worktrees and nonstandard ref storage.
        repo = folder / '.git'
        try:
            ref = (repo / 'HEAD').read_text().strip()
            branch = ref.removeprefix('ref: refs/heads/')
            if not VALID.fullmatch(branch):
                continue
            head = (repo / 'refs/heads' / branch).read_text().strip()
            if not re.fullmatch('[a-f0-9]{40,64}', head):
                raise ValueError
        except (OSError, ValueError):
            try:
                branch = git(folder, 'branch', '--show-current')
                head = git(folder, 'rev-parse', 'HEAD')
            except (OSError, RuntimeError):
                continue
        if VALID.fullmatch(branch):
            paths.setdefault(branch, (folder, head))
    return paths


def snapshot(refs, paths, previous):
    result = {}
    for key, target in refs.items():
        path, head = paths.get(key, (ROOT.parent / ('OASIS-' + key.removeprefix('team/').upper()), ''))
        old = previous.get(key)
        try:
            if not head:
                if path.exists():
                    raise RuntimeError(f'Dossier occupé ou branche différente · {path}')
                state = State(path, target, None, 'Installer')
            elif not (path / '.git').exists():
                raise RuntimeError(f'Copie manquante · {path}')
            else:
                signature = build_signature(path)
                if old and (old.target, old.head, old.path, old.signature) == (target, head, path, signature) and not old.error:
                    state = old
                else:
                    state = describe(path, target, head, signature)
            result[key] = state
        except Exception as exc:
            result[key] = State(path, target, None, 'Bloqué', str(exc))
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
    signature: tuple = ()
    built: str = ''

    @property
    def needs_compile(self):
        return bool(self.built and self.head and self.built != self.head)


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


def build_signature(path):
    def info(file):
        try:
            st = file.stat()
            return st.st_mtime_ns, st.st_size, st.st_ino
        except OSError:
            return None
    return info(identity(path)), info(binary(path))


def built_revision(path, *, verify=False):
    """Read the binary's own identity independently of the source checkout."""
    try:
        meta = json.loads(identity(path).read_text('utf-8-sig'))
        rev, checksum = meta['revision'].lower(), meta['sha256'].lower()
        if not re.fullmatch('[a-f0-9]{40}', rev) or not binary(path).is_file():
            return ''
        if not re.fullmatch('[a-f0-9]{64}', checksum):
            return ''
        if verify and checksum != digest(binary(path)):
            return ''
        return rev
    except (OSError, KeyError, ValueError, TypeError, AttributeError):
        return ''


def inspect(branch, path, target):
    if not path.exists():
        return State(path, target, None, 'Installer')
    if not (path / '.git').exists():
        raise RuntimeError(f'Dossier occupé ou absent du dépôt · {path}')
    check(path, branch)
    if git(path, 'remote', 'get-url', 'origin') != git(ROOT, 'remote', 'get-url', 'origin'):
        raise RuntimeError(f'Origine différente · {path}')
    head = git(path, 'rev-parse', 'HEAD')
    return describe(path, target, head, build_signature(path))


def describe(path, target, head, signature):
    built = built_revision(path)
    action = 'Jouer' if built else 'Compiler'
    if head == target:
        return State(path, target, 0, action, head=head, signature=signature, built=built)
    # The central repo already has the remote history, even for separate clones.
    # Count playable steps, keeping a merge and its side history together.
    span = head + '..' + target
    rows = git(ROOT, 'rev-list', '--ancestry-path', '--parents', span).splitlines()
    parents = {}
    for row in rows:
        commit, *links = row.split()
        parents[commit] = links
    if target not in parents:
        # A remote rewind has no commits on the target side. A fork does.
        if not git(ROOT, 'rev-list', '--max-count=1', span):
            return State(path, target, None, 'Reculer', head=head, signature=signature)
        return State(path, target, None, 'Bloqué', f'Historique divergent · {path}')
    steps = []
    current = target
    while current != head:
        steps.append(current)
        current = next(p for p in parents[current] if p == head or p in parents)
    return State(path, target, len(steps), action, head=head, next_commit=steps[-1], signature=signature, built=built)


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
    if state.action == 'Reculer':
        target = state.target
        if git(ROOT, 'rev-parse', 'refs/remotes/origin/' + branch) != target:
            raise RuntimeError('Cible modifiée, actualiser les équipes')
        git(path, 'merge-base', '--is-ancestor', target, state.head)
        # Retain the entire old tip, including any commits made only locally.
        git(path, 'update-ref', f'refs/oasis/avant-recul/{branch}/{state.head}', state.head)
        git(path, 'reset', '--keep', target)
        if git(path, 'rev-parse', 'HEAD') != target:
            raise RuntimeError(f'Révision locale différente · {path}')
        return
    if not target or target == state.head:
        raise RuntimeError('Aucun commit à tirer')
    try:
        git(path, 'cat-file', '-e', target + '^{commit}')
    except RuntimeError:
        git(path, 'fetch', '--no-tags', '--no-write-fetch-head', 'origin', 'refs/heads/' + branch)
        validate(branch, state)
    git(path, 'merge', '--ff-only', target)
    if git(path, 'rev-parse', 'HEAD') != target:
        raise RuntimeError(f'Révision locale différente · {path}')


def validate(branch, state):
    check(state.path, branch)
    if git(state.path, 'remote', 'get-url', 'origin') != git(ROOT, 'remote', 'get-url', 'origin'):
        raise RuntimeError(f'Origine différente · {state.path}')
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
    while True:
        code = flat_match(command, options, path, log, progress)
        if not 1000 <= code < 1200:
            return
        # Same restart protocol as the multiplayer session launcher.
        options['env']['OASIS_NEW_MATCH'] = str(code)
        if progress:
            progress(('Préparation…', None))


def flat_match(command, options, path, log, progress):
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
        out.write(f'\n[OASIS] OASIS.exe exit={code} (0x{code & 0xffffffff:08X})\n'.encode())
        if lines:
            out.write(('\n'.join(lines[-32:]) + '\n').encode('utf-8'))
    if 1000 <= code < 1200:
        return code
    if code or not presented:
        reason = f'Échec 0x{code & 0xffffffff:08X}' if code else 'Fin avant la première image'
        detail = next((s for s in reversed(lines) if s.startswith(('coop startup=', 'erreur='))), '')
        raise RuntimeError(f'{reason}\n{detail}\n{log}')
    return code


class InvalidBuild(RuntimeError):
    pass


def session_env():
    # No launch state leaks from a different team, a terminal or a previous match.
    return {k:v for k,v in ENV.items() if not k.upper().startswith('OASIS_')}


def stage_runtime(branch, path, revision, log, *, historical=False, previous=None):
    release = binary(path).parent
    if branch in NATIVE:
        folder, args = NATIVE[branch]
        return dict(runtime={}, launch=dict(branch=branch, cwd=folder, args=args))
    inputs = Inputs(path, revision, historical)
    social = branch in ('team/social','team/hair01','team/hair02','team/hair03','team/clothe01')
    if previous and 'OASIS_SIDEWALK_MODEL' in previous and 'OASIS_SIDEWALK_CORNER' not in previous:
        previous = dict(previous, OASIS_SIDEWALK_CORNER=str(
            Path(previous['OASIS_SIDEWALK_MODEL']).with_name('coin_exterieur_patine.gltf')))
    if previous:
        try:
            verify_resources(previous)
        except InvalidBuild:
            previous = None  # Rebuild missing resources from the pinned revision.
    entry = inputs.configure(social, indexed=bool(previous))
    if social:
        inputs.social(release)
    output = inputs.root / 'launch.json'
    output.unlink(missing_ok=True)
    env = session_env()
    for name in ('OASIS_BAKE_CACHE','OASIS_CACHE_BUDGET_GIB','OASIS_LSS_VRAM_INDICES',
                 'OASIS_SOCIAL_AGENT','OASIS_SOCIAL_RUNTIME','OASIS_EARTH_LEGACY'):
        if name in ENV:
            env[name] = ENV[name]
    if historical:
        env.pop('OASIS_EARTH_LEGACY',None)
    if branch=='team/social' and previous and 'OASIS_LSS_VRAM_INDICES' in previous:
        env['OASIS_LSS_VRAM_INDICES'] = previous['OASIS_LSS_VRAM_INDICES']
    env.update(SESSION_ENTRY=str(entry), SESSION_OUTPUT=str(output),
               SESSION_ADAPTER=str(Path(__file__).with_name('prepare_runtime.ps1')),
               SESSION_BINARY=str(binary(path)), SESSION_REPO=str(path), SESSION_BRANCH=branch,
               OASIS_SOURCE_REVISION=revision)
    # cmd's /c gets a simple relative command even for paths with spaces.
    command = [os.environ.get('COMSPEC','cmd.exe'), '/d','/c',
               str((inputs.root/'configure.cmd').relative_to(path))]
    with log.open('ab') as out:
        result = subprocess.run(command, cwd=path, env=env, stdout=out,
                                stderr=subprocess.STDOUT, creationflags=FLAGS)
    if result.returncode or not output.is_file():
        raise RuntimeError(f'Préparation des ressources {revision[:8]} échouée · {log}')
    record = json.loads(output.read_text('utf-8-sig'))
    settings = record['runtime']
    if previous:
        # Reuse only the indexed resources. Older generic profiles could contain
        # wrong modes and soil settings, so take flags from the compiled scripts.
        settings.update({k:v for k,v in previous.items() if resource_key(k)})
        if not social:
            settings['OASIS_BASALT_LOG'] = str(path/'.oasis-local/basalt-latest.log')
    if settings.get('OASIS_SOURCE_REVISION','').lower() != revision or Path(record['cwd']) != release:
        raise RuntimeError("Lancement incompatible avec l'exécutable compilé")
    if social != (settings.get('OASIS_SESSION_MODE') == 'social'):
        raise RuntimeError('Mode de session incohérent')
    for key, value in settings.items():
        resource = Path(value)
        if resource.is_relative_to(path / 'assets'):
            settings[key] = str(release / resource.relative_to(path / 'assets'))
    launch = dict(branch=branch, args=record['args'], cwd=str(release.relative_to(path)),
                  managed=record['managed'], social=social)
    verify_resources(settings)
    return dict(runtime=settings, launch=launch)


def resource_key(key):
    return key.endswith(('_GLB','_MODEL')) or key.startswith('OASIS_COOP_') or key in (
        'OASIS_SIDEWALK_CORNER','OASIS_REGARD_FRAME','OASIS_FABLES_ASSET',
        'OASIS_FABLES_PRINT','OASIS_LIBRARY_PRINT','OASIS_CULTURE_BOOKCASE',
        'OASIS_CULTURE_SOFA','OASIS_ATELIER')


def verify_resources(settings):
    for key, value in settings.items():
        if not re.fullmatch('OASIS_[A-Z0-9_]+', key) or not isinstance(value,str):
            raise InvalidBuild('Manifeste de ressources invalide')
        if resource_key(key) and (not value or not Path(value).exists()):
            raise InvalidBuild(f'Ressource absente · {key} · {value}')


def load_session(branch, state, log, progress):
    path = state.path
    if not state.built or built_revision(path, verify=True) != state.built:
        raise InvalidBuild('Exécutable modifié · actualiser ou recompiler')
    meta = json.loads(identity(path).read_text('utf-8-sig'))
    if 'launch' not in meta:
        # One-time migration only. Resolve from the actual binary's commit, even if
        # several pulls have already replaced run.bat, the scripts and model archives.
        if progress:
            progress(('Préparation…',None))
        meta.update(stage_runtime(branch,path,state.built,log,historical=True,
                                  previous=meta.get('runtime')))
        if built_revision(path, verify=True) != state.built:
            raise InvalidBuild('Compilation modifiée pendant la préparation')
        write_identity(path,meta)
    launch = meta['launch']
    if launch.get('branch') != branch or not isinstance(launch.get('args'),list) or not all(
            isinstance(a,str) for a in launch['args']):
        raise InvalidBuild('Paramètres de lancement invalides')
    verify_resources(meta['runtime'])
    return launch, meta['runtime']


@contextmanager
def session_cache(env, inputs, managed, log):
    root = env.get('OASIS_BAKE_CACHE')
    if not root:
        yield
        return
    cache = Path(root)
    cache.mkdir(parents=True,exist_ok=True)
    start = datetime.now(timezone.utc).isoformat()
    # Windows opens this file shared for read/write, conflicting with the
    # exclusive lease used by the team's existing CacheSession.ps1 maintenance.
    lease = (cache/'.oasis-cache.lock').open('a+b')
    try:
        yield
    finally:
        lease.close()
        if managed:
            settings = dict(env, SESSION_CACHE_SCRIPT=str(inputs.tools / 'CacheSession.ps1'),
                            SESSION_START=start)
            command = ['powershell.exe','-NoProfile','-ExecutionPolicy','Bypass','-Command',
                       ". $env:SESSION_CACHE_SCRIPT; Invoke-OasisCacheMaintenance "
                       "-Root $env:OASIS_BAKE_CACHE -SessionStart ([DateTimeOffset]::Parse($env:SESSION_START).UtcDateTime)"]
            with log.open('ab') as out:
                subprocess.run(command, env=settings, stdout=out, stderr=subprocess.STDOUT,
                               creationflags=FLAGS)


def play(branch, state, choice, progress, log):
    path = state.path
    launch, settings = load_session(branch,state,log,progress)
    inputs = Inputs(path,state.built,False)
    env = session_env()
    env.update(settings)
    env['OASIS_SOURCE_REVISION'] = state.built
    if branch == FLAT:
        env['OASIS_FLAT_CHOICE'] = str(choice)
    exe = binary(path)
    cwd = path / launch['cwd']
    if cwd not in (path, exe.parent, exe.parent.parent):
        raise InvalidBuild('Dossier de lancement invalide')
    command = [str(exe), *launch['args']]
    if launch.get('social'):
        env['SESSION_DATA'] = str(inputs.root)
        command = ['powershell.exe','-NoProfile','-ExecutionPolicy','Bypass','-File',
                   str(inputs.tools/'social/RunSocial.ps1'),'-Exe',str(exe),
                   '-Repo',str(path),'-Bin',str(exe.parent)]
    options = dict(cwd=cwd,env=env,stderr=subprocess.STDOUT,creationflags=FLAGS)
    if progress and branch != FLAT:
        progress(('En jeu',None))
    local = path / '.oasis-local'
    local.mkdir(exist_ok=True)
    if 'OASIS_BASALT_LOG' in env:
        journal = local/'basalt-latest.log'
        env['OASIS_BASALT_LOG'] = str(journal)
        journal.write_text(f'basalt_session revision={state.built} checkout={state.head}\n',encoding='utf-8')
    with session_cache(env,inputs,launch.get('managed'),log):
        if branch == FLAT:
            return run_flat(command, options, path, log, progress)
        with log.open('wb') as out:
            result = subprocess.run(command, stdout=out, **options)
        if result.returncode:
            raise RuntimeError(f"Échec {result.returncode} · {log}")


def write_identity(path,meta):
    with tempfile.NamedTemporaryFile('w', dir=binary(path).parent, delete=False) as f:
        json.dump(meta, f)
    os.replace(f.name, identity(path))


def execute(branch, state, playing, choice=None, progress=None):
    path = state.path
    suffix = '-run.bat.log' if playing else '-build.bat.log'
    log = ROOT / '.oasis-local' / (branch.removeprefix('team/') + suffix)
    log.parent.mkdir(exist_ok=True)
    if playing:
        return play(branch, state, choice, progress, log)

    validate(branch,state)
    identity(path).unlink(missing_ok=True)
    command = [os.environ.get('COMSPEC', 'cmd.exe'), '/d', '/c', 'build.bat']
    with log.open('wb') as out:
        result = subprocess.run(command,cwd=path,env=ENV,stdout=out,stderr=subprocess.STDOUT,creationflags=FLAGS)
    if result.returncode:
        raise RuntimeError(f"Échec {result.returncode} · {log}")
    validate(branch,state)
    meta = dict(revision=state.head, sha256=digest(binary(path)))
    # The team's packaging script verifies this identity before staging models.
    write_identity(path,meta)
    try:
        meta.update(stage_runtime(branch,path,state.head,log))
        validate(branch,state)
        write_identity(path,meta)
    except Exception:
        identity(path).unlink(missing_ok=True)
        raise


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
    raise RuntimeError('Audio requiert CMake et les outils C++ de Visual Studio.')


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
                raise RuntimeError(f'Audio · code {result.returncode}\n{detail}\n{log}')
        if not (exe.is_file() and stamp_file.is_file() and
                stamp_file.read_text().strip() == revision):
            progress('Compilation…')
            cmake = fairlady_cmake()
            stamp_file.unlink(missing_ok=True)
            run([cmake, '-S', str(source), '-B', str(build), '-A', 'x64'])
            run([cmake, '--build', str(build), '--config', 'Release', '--target', 'FairladyLab', '--parallel'])
            if not exe.is_file():
                raise RuntimeError(f'Exécutable audio absent. Journal {log}')
            stamp_file.write_text(revision)
        progress('Ouvert')
        run([str(exe), '--windowed'])
