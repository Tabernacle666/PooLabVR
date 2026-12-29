"""An independent owner for the Planète Visites build and its final manifest.

Integration can close or replace itself at any point. No subprocess pipes
or waits belong to the UI. The on-disk atlas belongs only to Planète Visites.
"""
from pathlib import Path
import os
import subprocess
import sys

import workshops as ws

TEAM = 'team/planete-visites'


def folder(path):
    return path / '.oasis-local' / 'world50'


def lock_one(stream):
    stream.seek(0)
    if os.name == 'nt':
        import msvcrt
        msvcrt.locking(stream.fileno(), msvcrt.LK_NBLCK, 1)
    else:
        import fcntl
        fcntl.flock(stream, fcntl.LOCK_EX | fcntl.LOCK_NB)


def in_use(file):
    if not file.exists():
        return False
    try:
        with file.open('r+b') as stream:
            lock_one(stream)
    except OSError:
        return True
    return False


def resume_variants(branch, state):
    """Wake the team's dispatcher. All recipes, files and ownership stay with the team."""
    cache = folder(state.path)
    if not cache.is_dir():
        return
    tools = state.path / 'tools'
    dispatcher = tools / 'world50_jobs.py'
    tickets = list(cache.glob('*.pending'))
    if not tickets:
        return
    if dispatcher.is_file():
        commands = [(dispatcher, 'resume')]
    elif branch == 'team/planete-lean':
        # Older Lean checkouts had a tracked worker per pending ticket.
        commands = [(tools / ('world50_' + ticket.stem + '.py'), 'worker')
                    for ticket in tickets if ticket.stem.isidentifier()
                    and not in_use(ticket.with_suffix('.lock'))]
    else:
        return
    for script, action in commands:
        if not script.is_file():
            continue
        ws.validate(branch, state)
        ws.git(state.path, 'ls-files', '--error-unmatch', script.relative_to(state.path).as_posix())
        with (cache / 'variants.log').open('ab') as out:
            subprocess.Popen(['py', '-3', '-E', '-u', str(script), action],
                             cwd=state.path, stdin=subprocess.DEVNULL, stdout=out,
                             stderr=subprocess.STDOUT, close_fds=True,
                             creationflags=ws.FLAGS | getattr(subprocess, 'BELOW_NORMAL_PRIORITY_CLASS', 0))


def active(path):
    cache = folder(path)
    return any(in_use(cache / name) for name in ('integration.lock', 'writer.lock', 'tiles.lock'))


def paused(path):
    return (folder(path) / 'pause.requested').exists()


def interrupted(state):
    cache = folder(state.path)
    if paused(state.path):
        return False
    ticket = cache / 'compilation.pending'
    if ticket.exists() and ((cache / 'resume.pending').exists() or
                            (cache / 'world50.z3.partial').exists() or
                            not (cache / 'compilation.error').exists()):
        # Do not silently compile a different checkout.
        return ticket.read_text('ascii').strip() == state.head
    if (cache / 'resume.pending').exists():
        return True
    # First upgrade, before the baker had explicit pause/intent markers.
    return (not state.built and (cache / 'world50.z3.partial').is_file()
            and not (cache / 'world50.gpu').is_file())


def start(state):
    cache = folder(state.path)
    cache.mkdir(parents=True, exist_ok=True)
    with (cache / 'supervision.log').open('ab') as out:
        return subprocess.Popen([sys.executable, '-E', str(Path(__file__).resolve()),
                                 str(state.path), state.head], cwd=ws.ROOT,
                                creationflags=ws.FLAGS, stdin=subprocess.DEVNULL,
                                stdout=out, stderr=subprocess.STDOUT, close_fds=True)


def execute(state):
    cache = folder(state.path)
    cache.mkdir(parents=True, exist_ok=True)
    with (cache / 'integration.lock').open('a+b') as lock:
        lock_one(lock)
        if in_use(cache / 'writer.lock') or in_use(cache / 'tiles.lock'):
            return
        ws.validate(TEAM, state)
        ticket = cache / 'compilation.pending'
        tmp = ticket.with_suffix('.new')
        tmp.write_text(state.head, encoding='ascii')
        tmp.replace(ticket)
        error = cache / 'compilation.error'
        error.unlink(missing_ok=True)
        # Older windows could unlink a partial file even on Escape. Preserve
        # its existing bytes before restarting that particular version.
        archive = cache / 'world50.z3.partial'
        script = state.path / 'tools' / 'world50_build.py'
        guard = cache / 'world50.pre-resume'
        if archive.is_file() and script.is_file() and b'pause.requested' not in script.read_bytes():
            if not guard.exists():
                os.link(archive, guard)
        try:
            ws.execute(TEAM, state, False)
        except Exception as exc:
            error.write_text(str(exc), encoding='utf-8')
            raise
        finally:
            if guard.exists() and not archive.exists() and not (cache / 'world50.gpu').exists():
                os.link(guard, archive)
                (cache / 'pause.requested').touch()
        ticket.unlink(missing_ok=True)


if __name__ == '__main__':
    path, head = Path(sys.argv[1]), sys.argv[2]
    execute(ws.State(path, head, 0, 'Compiler', head=head))
