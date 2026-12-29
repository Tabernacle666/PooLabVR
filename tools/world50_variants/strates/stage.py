"""Keep an in-use worker independent of relinks, pulls and launcher restarts."""
from pathlib import Path
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile

FILES = ('World50Strates.dll', 'nvcomp64_6.dll', 'nvcomp_cpu64_6.dll')

def digest(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()

def stage(library, sdk, local):
    root = Path(__file__).resolve().parents[3]
    tree = subprocess.check_output(
        ['git', 'rev-parse', 'HEAD:tools/world50_variants/strates'], cwd=root, text=True).strip()
    paths = [library, sdk / FILES[1], sdk / FILES[2]]
    hashes = [digest(p) for p in paths]
    folder = local / 'strates-tools' / tree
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
                    raise ValueError('Compilation Strates modifiée pendant la copie')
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
    folder = job.parents[3] / 'strates-tools' / job.name
    hashes = json.loads((folder / 'current.json').read_text(encoding='ascii'))
    key = hashlib.sha256(''.join(hashes).encode('ascii')).hexdigest()
    dest = folder / key
    if [digest(dest / name) for name in FILES] != hashes:
        raise ValueError('Bibliothèques Strates modifiées')
    return dest / FILES[0]

if __name__ == '__main__':
    stage(*(Path(s).resolve() for s in sys.argv[1:]))
