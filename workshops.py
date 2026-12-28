"""OASIS worktrees. No window calls here. All operations run on workers."""
from dataclasses import dataclass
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
    for name in ('launcher.py', 'workshops.py', 'quest_usb.py'):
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


def session_defaults(branch):
    # Defaults previously set in the teams' run.bat and LaunchSession.ps1.
    settings = {'OASIS_SOIL_SLEEP_MM':'10'}
    mode = {'team/aventure':'aventure', 'team/marine':'marine', 'team/faune':'chantier',
            'team/mm2':'plage', 'team/objets-1994':'chantier',
            'team/moteur':'route', 'team/capacites':'route'}.get(branch)
    if mode:
        settings['OASIS_KENO'] = mode
    if branch == FLAT:
        settings['OASIS_COOP'] = '1'
    if branch == 'team/social' or branch.startswith('team/hair'):
        settings['OASIS_LSS_VRAM_INDICES'] = '1'
    return settings


def legacy_resources(branch, path):
    """Old builds have a SHA but no resource index. Use staged files only."""
    models = {}
    cache = path / 'build' / 'vehicle-lab'
    if cache.is_dir():
        for folder in sorted(cache.iterdir(), key=lambda f:f.stat().st_mtime_ns):
            name, _, digest = folder.name.rpartition('-')
            if not re.fullmatch('[a-fA-F0-9]{64}', digest):
                continue
            files = [p for p in folder.rglob('*') if p.suffix.lower() in ('.glb','.gltf')]
            if len(files) > 1:
                # Some kits include neighbouring street furniture in the same archive.
                primary = {'library':'bibliotheque_clairsemee.gltf', 'bench':'banc_parc_fer_forge_patine.gltf',
                           'shelter':'abribus_montreal_patine.gltf', 'mailbox':'boite_postale_communautaire_patine.gltf',
                           'bin':'corbeille_verte_cerceaux_patine.gltf', 'regard':'tampon_plein.glb',
                           'regard-cadre':'cadre_commun_810.glb'}
                files = [p for p in files if p.name == primary.get(name)]
            if len(files) == 1:
                models[name] = str(files[0])
    keys = {'book':'FABLES_ASSET', 'aventure':'90_GLB', 'regard-cadre':'REGARD_FRAME',
            'bookcase':'CULTURE_BOOKCASE', 'sofa':'CULTURE_SOFA'}
    for name in ('library','regard','bench','mailbox','bin','shelter','hydrant','shed','sidewalk'):
        keys[name] = name.upper()+'_MODEL'
    if branch == FLAT:
        for name in ('spx','municipal','lamp','shelter','hydrant','shed','shovel','rockstar','library','bench','bin'):
            keys[name] = 'COOP_'+name.upper()
        guitar = binary(path).parent / 'buildings/oasis/urban-guitar.gltf'
        if guitar.is_file():
            models['guitar'],keys['guitar'] = str(guitar),'COOP_GUITAR'
    return {'OASIS_'+keys.get(k,k.upper()+'_GLB'):v for k,v in models.items()}


def runtime_environment(branch, state, choice):
    path = state.path
    if not state.built or built_revision(path, verify=True) != state.built:
        raise InvalidBuild('Exécutable modifié · actualiser ou recompiler')
    meta = json.loads(identity(path).read_text('utf-8-sig'))
    settings = meta.get('runtime')
    if settings is None:
        settings = legacy_resources(branch, path)
    local = path / '.oasis-local'
    local.mkdir(exist_ok=True)
    env = ENV.copy()
    for key in ('OASIS_COOP', 'OASIS_NEW_MATCH', 'OASIS_FLAT_CHOICE'):
        env.pop(key,None)
    env.update(session_defaults(branch))
    if branch == 'team/marine':
        env.pop('OASIS_EARTH_LEGACY',None)
    for key, value in settings.items():
        if not re.fullmatch('OASIS_[A-Z0-9_]+', key) or not isinstance(value,str):
            raise InvalidBuild('Manifeste de ressources invalide')
        env[key] = value
    env.update(OASIS_SOURCE_REVISION=state.built, OASIS_SOURCE_DIRTY='0',
               OASIS_SESSION_MODE='beta', OASIS_BETA_NIGHT='0', OASIS_BETA_SUN='0',
               OASIS_BETA_MG2_REVIEW='0', OASIS_PLANET_BENCHMARK_KM='0',
               OASIS_PLANET_BENCHMARK_TREE='low', OASIS_PLANET_BAKE_ONLY='0',
               OASIS_BASALT_LOG=str(local / 'basalt-latest.log'))
    env.setdefault('OASIS_WORLD_BAKE',str(local / 'world-bake'))
    env.setdefault('OASIS_BAKE_CACHE',str(local / 'cache/session-bake'))
    Path(env['OASIS_BAKE_CACHE']).mkdir(parents=True,exist_ok=True)
    if branch == FLAT:
        env['OASIS_FLAT_CHOICE'] = str(choice)
    return env


def play(branch, state, choice, progress, log):
    env = runtime_environment(branch,state,choice)
    exe = binary(state.path)
    command = [str(exe), '--interactive']
    options = dict(cwd=exe.parent, env=env, stderr=subprocess.STDOUT, creationflags=FLAGS)
    Path(env['OASIS_BASALT_LOG']).write_text(
        f'basalt_session revision={state.built} checkout={state.head}\n', encoding='utf-8')
    if branch == FLAT:
        return run_flat(command, options, state.path, log, progress)
    with log.open('wb') as out:
        result = subprocess.run(command, stdout=out, **options)
    if result.returncode:
        raise RuntimeError(f"Échec {result.returncode} · {log}")


def stage_runtime(branch,path,log):
    if not (path / 'tools/LaunchSession.ps1').is_file() or not (path / 'tools/RunSession.ps1').is_file():
        return legacy_resources(branch,path)
    adapter = Path(__file__).with_name('prepare_runtime.ps1')
    output = binary(path).with_name('OASIS.runtime.json')
    output.unlink(missing_ok=True)
    command = ['powershell.exe','-NoProfile','-ExecutionPolicy','Bypass','-File',
               str(adapter),'-OutputFile',str(output)]
    env = ENV.copy()
    for name in list(env):
        if name.startswith('OASIS_LAUNCH_') or name in ('OASIS_COOP','OASIS_NEW_MATCH','OASIS_FLAT_CHOICE'):
            del env[name]
    env.update(session_defaults(branch))
    if branch == 'team/marine':
        env.pop('OASIS_EARTH_LEGACY',None)
        env['OASIS_LAUNCH_FIRST'] = 'beta'
    with log.open('ab') as out:
        result = subprocess.run(command,cwd=path,env=env,stdout=out,stderr=subprocess.STDOUT,creationflags=FLAGS)
    if result.returncode or not output.is_file():
        raise RuntimeError(f'Préparation des ressources échouée · {log}')
    settings = json.loads(output.read_text('utf-8-sig'))
    for key, value in settings.items():
        # Refer to the packaged copy, never to a mutable checked-out asset.
        resource = Path(value)
        if resource.is_relative_to(path / 'assets'):
            packaged = binary(path).parent / resource.relative_to(path / 'assets')
            if not packaged.exists():
                raise RuntimeError(f'Ressource absente du jeu compilé · {packaged}')
            settings[key] = str(packaged)
    return settings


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
        meta['runtime'] = stage_runtime(branch,path,log)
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
