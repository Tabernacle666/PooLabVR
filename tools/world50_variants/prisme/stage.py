"""Keep an in-use worker independent of relinks, pulls and launcher restarts."""
from pathlib import Path
import hashlib
import json
import os
import shutil
import sys
import tempfile

FILES = ('World50Prisme.dll', 'nvcomp64_6.dll', 'nvcomp_cpu64_6.dll')

def digest(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()

def stage(library, sdk, local):
    tree = json.loads(Path(__file__).with_name('recipe.json').read_text('ascii'))['continues']
    paths = [library, sdk / FILES[1], sdk / FILES[2]]
    hashes = [digest(p) for p in paths]
    folder = local / 'prisme-tools' / tree
    folder.mkdir(parents=True, exist_ok=True)
    key = hashlib.sha256(''.join(hashes).encode('ascii')).hexdigest()
    dest = folder / key
    if not dest.exists():
        with tempfile.TemporaryDirectory(dir=folder) as staging:
            tmp = Path(staging) / 'bin'
            tmp.mkdir()
            for name, src, expected in zip(FILES, paths, hashes):
                shutil.copyfile(src, tmp / name)
                if digest(tmp / name) != expected:
                    raise ValueError('Compilation Prisme modifiée pendant la copie')
            shutil.copyfile(sdk.parent / 'LICENSE', tmp / 'nvcomp-LICENSE.txt')
            try:
                tmp.rename(dest)
            except OSError:
                if not dest.is_dir():
                    raise
    manifest = folder / ('current-' + str(os.getpid()) + '.new')
    manifest.write_text(json.dumps(hashes), encoding='ascii')
    manifest.replace(folder / 'current.json')

def resolve(job):
    folder = job.parents[3] / 'prisme-tools' / job.name
    hashes = json.loads((folder / 'current.json').read_text(encoding='ascii'))
    key = hashlib.sha256(''.join(hashes).encode('ascii')).hexdigest()
    dest = folder / key
    if [digest(dest / name) for name in FILES] != hashes:
        raise ValueError('Bibliothèques Prisme modifiées')
    return dest / FILES[0]

if __name__ == '__main__':
    stage(*(Path(s).resolve() for s in sys.argv[1:]))
