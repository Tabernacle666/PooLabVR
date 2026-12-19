"""OASIS worktrees. No window calls here. All operations run on workers."""
from dataclasses import dataclass
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parent
FLAT = 'team/multiplayer'
ENV = dict(os.environ, GIT_TERMINAL_PROMPT='0', GCM_INTERACTIVE='Never')
FLAGS = getattr(subprocess, 'CREATE_NO_WINDOW', 0)
VALID = re.compile(r'team/[a-z0-9][a-z0-9-]*')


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


def catalog():
    # Some installations only track main and a fixed list of old workshops.
    git(ROOT, 'fetch', '--no-tags', '--no-write-fetch-head', '--prune', '--refmap=',
        'origin', '+refs/heads/team/*:refs/remotes/origin/team/*')
    paths = {}
    for line in git(ROOT, 'worktree', 'list', '--porcelain', '-z').split('\0'):
        if line.startswith('worktree '):
            folder = Path(line[9:])
        elif line.startswith('branch refs/heads/team/'):
            paths[line[18:]] = folder
    # Include independent clones and worktrees with nonstandard directory names.
    for folder in ROOT.parent.glob('OASIS-*'):
        if (folder / '.git').exists() and folder not in paths.values() and folder != ROOT:
            try:
                paths.setdefault(git(folder, 'branch', '--show-current'), folder)
            except RuntimeError:
                continue
    refs = git(ROOT, 'for-each-ref', '--format=%(refname:strip=3) %(objectname)',
               'refs/remotes/origin/team/')
    result = {}
    for line in refs.splitlines():
        branch, revision = line.split()
        if VALID.fullmatch(branch):
            result[branch] = (paths.get(branch, ROOT.parent / ('OASIS-' + branch[5:].upper())), revision)
    return result


@dataclass(frozen=True)
class State:
    path: Path
    target: str
    behind: int | None
    action: str
    error: str = ''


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


def ready(path, head):
    try:
        meta = json.loads(identity(path).read_text('utf-8-sig'))
        return meta['revision'] == head and meta['sha256'].lower() == digest(binary(path))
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
    if git(path, 'rev-parse', '--path-format=absolute', '--git-common-dir') != git(
            ROOT, 'rev-parse', '--path-format=absolute', '--git-common-dir'):
        git(path, 'fetch', '--no-tags', '--no-write-fetch-head', 'origin', 'refs/heads/' + branch)
    head = git(path, 'rev-parse', 'HEAD')
    if head != target:
        ahead, behind = map(int, git(path, 'rev-list', '--left-right', '--count',
                                     head + '...' + target).split())
        if ahead:
            return State(path, target, behind, 'Bloqué', f'{ahead} commit(s) locaux · {path}')
        return State(path, target, behind, 'Pull')
    return State(path, target, 0, 'Jouer' if ready(path, head) else 'Compiler')


def advance(branch, state):
    path, target = state.path, state.target
    if state.action == 'Installer':
        local = git(ROOT, 'branch', '--list', '--format=%(refname:short)', branch)
        if local:
            git(ROOT, 'worktree', 'add', str(path), branch)
        else:
            git(ROOT, 'worktree', 'add', '-b', branch, str(path), 'origin/' + branch)
    check(path, branch)
    # The fetch was done during discovery. Only advance to that exact revision.
    git(path, 'merge', '--ff-only', target)
    if git(path, 'rev-parse', 'HEAD') != target:
        raise RuntimeError(f'Révision locale différente · {path}')


def validate(branch, state):
    check(state.path, branch)
    if git(state.path, 'rev-parse', 'HEAD') != state.target:
        raise RuntimeError('Révision modifiée, actualiser les équipes')


def execute(branch, state, playing, choice=None):
    validate(branch, state)
    path = state.path
    env = ENV.copy()
    for key in ('OASIS_COOP', 'OASIS_NEW_MATCH', 'OASIS_FLAT_CHOICE'):
        env.pop(key, None)
    if playing:
        if not ready(path, state.target):
            raise RuntimeError('Exécutable à recompiler')
        if branch == FLAT:
            env['OASIS_FLAT_CHOICE'] = str(choice)
        script = 'run.bat'
    else:
        script = 'build.bat'
        identity(path).unlink(missing_ok=True)
    log = ROOT / '.oasis-local' / (branch[5:] + '-' + script + '.log')
    log.parent.mkdir(exist_ok=True)
    with log.open('wb') as out:
        result = subprocess.run([os.environ.get('COMSPEC', 'cmd.exe'), '/d', '/c', script],
                       cwd=path, env=env, stdout=out, stderr=subprocess.STDOUT,
                       creationflags=FLAGS, check=False)
    if result.returncode:
        raise RuntimeError(f"Échec {result.returncode} · {log}")
    if not playing:
        validate(branch, state)
        # Same identity contract as RunSession.ps1 -Build, without starting a game.
        meta = dict(revision=state.target, sha256=digest(binary(path)))
        with tempfile.NamedTemporaryFile('w', dir=binary(path).parent, delete=False) as f:
            json.dump(meta, f)
        os.replace(f.name, identity(path))


def order(item):
    branch, state = item
    return (-(state.behind if state.behind is not None else -1), branch)
